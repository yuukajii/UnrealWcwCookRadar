// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarHttpBridge.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "WcwCookRadarReporter.h"
#include "WcwCookRadarTypes.h"

namespace WcwRadarBridgeInternal
{
	static FSocket* GListenSocket = nullptr;
	static int32 GBoundPort = 0;
	static FTSTicker::FDelegateHandle GTickerHandle;

	struct FDeferredJumpItem
	{
		FString AssetObjectPath;
		bool bOpenAssetEditor = true;
	};

	struct FClosingSocketItem
	{
		FSocket* Socket = nullptr;
		double CloseAtSeconds = 0.0;
	};

	static TArray<FDeferredJumpItem> GDeferredJumps;
	static TArray<FClosingSocketItem> GPendingCloses;
	static bool GbSkipLoadThisTickForAckFlush = false;

	static int32 HexDigitToInt(char C)
	{
		if (C >= '0' && C <= '9') return C - '0';
		if (C >= 'a' && C <= 'f') return 10 + (C - 'a');
		if (C >= 'A' && C <= 'F') return 10 + (C - 'A');
		return -1;
	}

	static FString UrlDecodeUtf8(const FString& Encoded)
	{
		FTCHARToUTF8 Utf8In(*Encoded);
		const char* Src = Utf8In.Get();
		const int32 Len = Utf8In.Length();

		TArray<uint8> Bytes;
		Bytes.Reserve(Len + 1);

		for (int32 i = 0; i < Len; ++i)
		{
			const char C = Src[i];
			if (C == '+')
			{
				Bytes.Add((uint8)' ');
			}
			else if (C == '%' && (i + 2) < Len)
			{
				const int32 Hi = HexDigitToInt(Src[i + 1]);
				const int32 Lo = HexDigitToInt(Src[i + 2]);
				if (Hi >= 0 && Lo >= 0)
				{
					Bytes.Add((uint8)((Hi << 4) | Lo));
					i += 2;
					continue;
				}
				Bytes.Add((uint8)C);
			}
			else
			{
				Bytes.Add((uint8)C);
			}
		}
		Bytes.Add(0);
		return FString(UTF8_TO_TCHAR((const ANSICHAR*)Bytes.GetData()));
	}

	static void ParseQueryParams(const FString& QueryString, TMap<FString, FString>& OutParams)
	{
		TArray<FString> Pairs;
		QueryString.ParseIntoArray(Pairs, TEXT("&"), /*InCullEmpty=*/true);
		for (const FString& Pair : Pairs)
		{
			FString KeyRaw, ValRaw;
			if (Pair.Split(TEXT("="), &KeyRaw, &ValRaw))
			{
				OutParams.Add(UrlDecodeUtf8(KeyRaw), UrlDecodeUtf8(ValRaw));
			}
			else
			{
				OutParams.Add(UrlDecodeUtf8(Pair), FString());
			}
		}
	}

	static bool IsSafeJsonpCallback(const FString& Cb)
	{
		if (Cb.IsEmpty() || Cb.Len() > 64)
		{
			return false;
		}
		for (int32 i = 0; i < Cb.Len(); ++i)
		{
			const TCHAR Ch = Cb[i];
			const bool bOk = (Ch >= TEXT('a') && Ch <= TEXT('z'))
				|| (Ch >= TEXT('A') && Ch <= TEXT('Z'))
				|| (Ch >= TEXT('0') && Ch <= TEXT('9'))
				|| (Ch == TEXT('_'));
			if (!bOk)
			{
				return false;
			}
		}
		return true;
	}

	static bool PreFlightValidateGameAsset(const FString& RawAssetPath, FString& OutNormalizedObjectPath, FString& OutErrorReason)
	{
		FString Trimmed = RawAssetPath;
		Trimmed.TrimStartAndEndInline();
		if (Trimmed.IsEmpty())
		{
			OutErrorReason = TEXT("empty_asset_path");
			return false;
		}
		if (Trimmed.Contains(TEXT("..")) || !Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
		{
			OutErrorReason = TEXT("outside_game_mount");
			return false;
		}

		FString PkgName = FPackageName::ObjectPathToPackageName(Trimmed);
		if (PkgName.IsEmpty() || !FPackageName::IsValidLongPackageName(PkgName))
		{
			OutErrorReason = TEXT("invalid_package_name");
			return false;
		}

		// Normalize bare package path "/Game/Foo/Bar" -> "/Game/Foo/Bar.Bar"
		if (!Trimmed.Contains(TEXT(".")))
		{
			const FString ShortName = FPackageName::GetLongPackageAssetName(PkgName);
			OutNormalizedObjectPath = FString::Printf(TEXT("%s.%s"), *PkgName, *ShortName);
		}
		else
		{
			OutNormalizedObjectPath = Trimmed;
		}

		// Fast < 1ms zero-load existence check via IAssetRegistry + disk package check
		bool bFoundInRegistry = false;
		if (FAssetRegistryModule* ARM = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
		{
			TArray<FAssetData> PkgAssets;
			ARM->Get().GetAssetsByPackageName(FName(*PkgName), PkgAssets, /*bIncludeOnlyOnDiskAssets=*/false);
			bFoundInRegistry = (PkgAssets.Num() > 0);
		}

		if (!bFoundInRegistry && !FPackageName::DoesPackageExist(PkgName))
		{
			OutErrorReason = TEXT("package_not_found");
			return false;
		}

		return true;
	}

	static void SendInstantHttpResponse(FSocket* ClientSock, int32 StatusCode, const TCHAR* StatusText, const FString& BodyUtf8Text, const TCHAR* ContentType)
	{
		if (!ClientSock)
		{
			return;
		}

		FTCHARToUTF8 BodyBytes(*BodyUtf8Text);
		const int32 BodyLen = BodyBytes.Length();

		const FString Header = FString::Printf(
			TEXT("HTTP/1.1 %d %s\r\n")
			TEXT("Content-Type: %s; charset=utf-8\r\n")
			TEXT("Content-Length: %d\r\n")
			TEXT("Access-Control-Allow-Origin: *\r\n")
			TEXT("Access-Control-Allow-Methods: GET, OPTIONS\r\n")
			TEXT("Access-Control-Allow-Headers: *\r\n")
			TEXT("Access-Control-Allow-Private-Network: true\r\n")
			TEXT("Cache-Control: no-store, no-cache, must-revalidate\r\n")
			TEXT("Connection: close\r\n\r\n"),
			StatusCode,
			StatusText,
			ContentType,
			BodyLen);

		FTCHARToUTF8 HeaderBytes(*Header);
		TArray<uint8> Packet;
		Packet.Reserve(HeaderBytes.Length() + BodyLen);
		Packet.Append((const uint8*)HeaderBytes.Get(), HeaderBytes.Length());
		if (BodyLen > 0)
		{
			Packet.Append((const uint8*)BodyBytes.Get(), BodyLen);
		}

		int32 TotalSent = 0;
		while (TotalSent < Packet.Num())
		{
			int32 BytesSent = 0;
			if (!ClientSock->Send(Packet.GetData() + TotalSent, Packet.Num() - TotalSent, BytesSent) || BytesSent <= 0)
			{
				break;
			}
			TotalSent += BytesSent;
		}
	}

	static void DestroySocket(FSocket*& Sock)
	{
		if (Sock)
		{
			Sock->Close();
			if (ISocketSubsystem* Sub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
			{
				Sub->DestroySocket(Sock);
			}
			Sock = nullptr;
		}
	}
}

void FWcwCookRadarHttpBridge::Start()
{
	if (IsRunningCommandlet() || WcwRadarBridgeInternal::GListenSocket != nullptr)
	{
		return;
	}

	ISocketSubsystem* SocketSub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSub)
	{
		return;
	}

	for (int32 Port = FirstBridgePort; Port <= LastBridgePort; ++Port)
	{
		TSharedRef<FInternetAddr> Addr = SocketSub->CreateInternetAddr();
		Addr->SetLoopbackAddress();
		Addr->SetPort(Port);

		FSocket* Candidate = SocketSub->CreateSocket(NAME_Stream, TEXT("WcwCookRadarLoopbackBridge"), Addr->GetProtocolType());
		if (!Candidate)
		{
			continue;
		}

		Candidate->SetReuseAddr(false);
		Candidate->SetNonBlocking(true);
		Candidate->SetNoDelay(true);

		if (Candidate->Bind(*Addr) && Candidate->Listen(16))
		{
			WcwRadarBridgeInternal::GListenSocket = Candidate;
			WcwRadarBridgeInternal::GBoundPort = Port;
			UE_LOG(LogWcwCookRadar, Display, TEXT("WCW Cook Radar Instant-ACK Editor Bridge bound to 127.0.0.1:%d"), Port);
			break;
		}

		WcwRadarBridgeInternal::DestroySocket(Candidate);
	}

	if (WcwRadarBridgeInternal::GListenSocket)
	{
		WcwRadarBridgeInternal::GTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateStatic(&FWcwCookRadarHttpBridge::TickBridge),
			0.02f);
	}
}

void FWcwCookRadarHttpBridge::Stop()
{
	if (WcwRadarBridgeInternal::GTickerHandle.IsValid())
	{
		FTSTicker::RemoveTicker(WcwRadarBridgeInternal::GTickerHandle);
		WcwRadarBridgeInternal::GTickerHandle.Reset();
	}

	DrainAndClosePendingSockets(/*bForceCloseAll=*/true);
	WcwRadarBridgeInternal::GDeferredJumps.Reset();
	WcwRadarBridgeInternal::DestroySocket(WcwRadarBridgeInternal::GListenSocket);
	WcwRadarBridgeInternal::GBoundPort = 0;
}

int32 FWcwCookRadarHttpBridge::GetBoundPort()
{
	return (WcwRadarBridgeInternal::GBoundPort > 0) ? WcwRadarBridgeInternal::GBoundPort : FirstBridgePort;
}

bool FWcwCookRadarHttpBridge::TickBridge(float DeltaTime)
{
	WcwRadarBridgeInternal::GbSkipLoadThisTickForAckFlush = false;

	ProcessIncomingConnections();
	DrainAndClosePendingSockets(/*bForceCloseAll=*/false);

	// Defer heavy UObject TryLoad() + OpenEditorForAsset() to the NEXT GameThread tick after sending HTTP 200 OK
	// so the browser always receives the Instant-ACK packet without waiting on synchronous DDC/shader work.
	if (!WcwRadarBridgeInternal::GbSkipLoadThisTickForAckFlush && WcwRadarBridgeInternal::GDeferredJumps.Num() > 0)
	{
		ExecuteOneDeferredJump();
	}

	return true;
}

void FWcwCookRadarHttpBridge::ProcessIncomingConnections()
{
	FSocket* ListenSock = WcwRadarBridgeInternal::GListenSocket;
	if (!ListenSock)
	{
		return;
	}

	bool bHasPending = false;
	while (ListenSock->HasPendingConnection(bHasPending) && bHasPending)
	{
		FSocket* ClientSock = ListenSock->Accept(TEXT("WcwCookRadarBridgeClient"));
		if (!ClientSock)
		{
			break;
		}

		ClientSock->SetNonBlocking(true);
		ClientSock->SetNoDelay(true);

		uint8 Buffer[4096];
		int32 BytesRead = 0;
		if (!ClientSock->Recv(Buffer, sizeof(Buffer) - 1, BytesRead) || BytesRead <= 0)
		{
			// Socket connected on loopback; give a brief non-blocking retry or schedule clean close
			WcwRadarBridgeInternal::GPendingCloses.Add({ ClientSock, FPlatformTime::Seconds() + 0.20 });
			continue;
		}
		Buffer[BytesRead] = 0;

		const FString RawReq(UTF8_TO_TCHAR((const ANSICHAR*)Buffer));
		int32 LineEnd = INDEX_NONE;
		const FString RequestLine = RawReq.FindChar(TEXT('\n'), LineEnd) ? RawReq.Left(LineEnd).TrimEnd() : RawReq;

		TArray<FString> ReqParts;
		RequestLine.ParseIntoArrayWS(ReqParts);
		if (ReqParts.Num() < 2)
		{
			WcwRadarBridgeInternal::SendInstantHttpResponse(ClientSock, 400, TEXT("Bad Request"), TEXT("{\"ok\":false}"), TEXT("application/json"));
			WcwRadarBridgeInternal::GPendingCloses.Add({ ClientSock, FPlatformTime::Seconds() + 0.20 });
			continue;
		}

		const FString& Verb = ReqParts[0];
		const FString& FullTarget = ReqParts[1];

		if (Verb.Equals(TEXT("OPTIONS"), ESearchCase::IgnoreCase))
		{
			WcwRadarBridgeInternal::SendInstantHttpResponse(ClientSock, 204, TEXT("No Content"), TEXT(""), TEXT("text/plain"));
			WcwRadarBridgeInternal::GPendingCloses.Add({ ClientSock, FPlatformTime::Seconds() + 0.20 });
			continue;
		}

		FString RoutePath = FullTarget;
		FString QueryStr;
		FullTarget.Split(TEXT("?"), &RoutePath, &QueryStr);

		TMap<FString, FString> Params;
		WcwRadarBridgeInternal::ParseQueryParams(QueryStr, Params);

		FString CallbackName;
		if (const FString* CbPtr = Params.Find(TEXT("cb")))
		{
			CallbackName = *CbPtr;
		}
		else if (const FString* CallbackPtr = Params.Find(TEXT("callback")))
		{
			CallbackName = *CallbackPtr;
		}
		const bool bUseJsonp = WcwRadarBridgeInternal::IsSafeJsonpCallback(CallbackName);

		auto ReplyJsonOrJsonp = [&](const FString& JsonPayload)
		{
			if (bUseJsonp)
			{
				const FString JsBody = FString::Printf(TEXT("/**/typeof %s==='function'&&%s(%s);"), *CallbackName, *CallbackName, *JsonPayload);
				WcwRadarBridgeInternal::SendInstantHttpResponse(ClientSock, 200, TEXT("OK"), JsBody, TEXT("application/javascript"));
			}
			else
			{
				WcwRadarBridgeInternal::SendInstantHttpResponse(ClientSock, 200, TEXT("OK"), JsonPayload, TEXT("application/json"));
			}
		};

		if (RoutePath.Equals(TEXT("/ping"), ESearchCase::IgnoreCase))
		{
			const FString Payload = FString::Printf(
				TEXT("{\"ok\":true,\"plugin\":\"WcwCookRadar\",\"version\":\"%s\",\"port\":%d}"),
				WCW_COOK_RADAR_VERSION_TEXT,
				WcwRadarBridgeInternal::GBoundPort);
			ReplyJsonOrJsonp(Payload);
		}
		else if (RoutePath.Equals(TEXT("/open"), ESearchCase::IgnoreCase))
		{
			const FString RawAsset = Params.FindRef(TEXT("asset"));
			const FString ModeParam = Params.FindRef(TEXT("mode"));
			const bool bOpenEditor = !ModeParam.Equals(TEXT("sync"), ESearchCase::IgnoreCase);

			FString NormalizedObjPath;
			FString ErrReason;
			if (WcwRadarBridgeInternal::PreFlightValidateGameAsset(RawAsset, NormalizedObjPath, ErrReason))
			{
				// Deduplicate rapid double-clicks on the same asset
				const bool bAlreadyQueued = WcwRadarBridgeInternal::GDeferredJumps.ContainsByPredicate(
					[&NormalizedObjPath](const WcwRadarBridgeInternal::FDeferredJumpItem& Item)
					{
						return Item.AssetObjectPath.Equals(NormalizedObjPath, ESearchCase::IgnoreCase);
					});
				if (!bAlreadyQueued)
				{
					WcwRadarBridgeInternal::GDeferredJumps.Add({ NormalizedObjPath, bOpenEditor });
				}
				WcwRadarBridgeInternal::GbSkipLoadThisTickForAckFlush = true;

				const FString Payload = FString::Printf(
					TEXT("{\"ok\":true,\"queued\":true,\"port\":%d}"),
					WcwRadarBridgeInternal::GBoundPort);
				ReplyJsonOrJsonp(Payload);
			}
			else
			{
				const FString Payload = FString::Printf(
					TEXT("{\"ok\":false,\"reason\":\"%s\"}"),
					*ErrReason);
				ReplyJsonOrJsonp(Payload);
			}
		}
		else
		{
			WcwRadarBridgeInternal::SendInstantHttpResponse(ClientSock, 404, TEXT("Not Found"), TEXT("{\"ok\":false,\"reason\":\"not_found\"}"), TEXT("application/json"));
		}

		// Hold socket open for 0.20s draining trailing recv bytes before closing so Winsock never sends TCP RST
		WcwRadarBridgeInternal::GPendingCloses.Add({ ClientSock, FPlatformTime::Seconds() + 0.20 });
	}
}

void FWcwCookRadarHttpBridge::DrainAndClosePendingSockets(bool bForceCloseAll)
{
	const double Now = FPlatformTime::Seconds();
	uint8 Trash[512];

	for (int32 Idx = WcwRadarBridgeInternal::GPendingCloses.Num() - 1; Idx >= 0; --Idx)
	{
		WcwRadarBridgeInternal::FClosingSocketItem& Item = WcwRadarBridgeInternal::GPendingCloses[Idx];
		if (!Item.Socket)
		{
			WcwRadarBridgeInternal::GPendingCloses.RemoveAtSwap(Idx);
			continue;
		}

		int32 ReadBytes = 0;
		while (Item.Socket->Recv(Trash, sizeof(Trash), ReadBytes) && ReadBytes > 0)
		{
		}

		if (bForceCloseAll || Now >= Item.CloseAtSeconds)
		{
			Item.Socket->Shutdown(ESocketShutdownMode::Write);
			WcwRadarBridgeInternal::DestroySocket(Item.Socket);
			WcwRadarBridgeInternal::GPendingCloses.RemoveAtSwap(Idx);
		}
	}
}

void FWcwCookRadarHttpBridge::ExecuteOneDeferredJump()
{
	if (WcwRadarBridgeInternal::GDeferredJumps.Num() == 0)
	{
		return;
	}

	const WcwRadarBridgeInternal::FDeferredJumpItem NextItem = WcwRadarBridgeInternal::GDeferredJumps[0];
	WcwRadarBridgeInternal::GDeferredJumps.RemoveAt(0);

	FWcwCookRadarReporter::JumpToAssetInEditor(NextItem.AssetObjectPath, NextItem.bOpenAssetEditor);
}
