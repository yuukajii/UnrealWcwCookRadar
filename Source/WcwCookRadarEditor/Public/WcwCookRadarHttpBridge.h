// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

class FSocket;

/**
 * Instant-ACK 127.0.0.1 Loopback Editor Jump Bridge (UE 5.3-5.8+).
 *
 * - Binds strictly to 127.0.0.1 (SetLoopbackAddress(), SetReuseAddr(false)) across ports 38420..38434.
 * - Never runs in Commandlet mode.
 * - Validates /Game/... package existence via IAssetRegistry in < 1 ms, immediately returns HTTP 200 OK
 *   (JSONP or CORS/PNA JSON), drains & closes sockets gracefully after 0.20 s to prevent Winsock TCP RST,
 *   and defers heavy UObject loading + Asset Editor opening to a subsequent GameThread tick.
 */
class WCWCOOKRADAREDITOR_API FWcwCookRadarHttpBridge
{
public:
	static constexpr int32 FirstBridgePort = 38420;
	static constexpr int32 LastBridgePort  = 38434;

	static void Start();
	static void Stop();
	static int32 GetBoundPort();

private:
	struct FPendingJumpRequest
	{
		FString AssetObjectPath;
		bool bOpenAssetEditor = true;
	};

	struct FPendingSocketClose
	{
		FSocket* Socket = nullptr;
		double CloseAtPlatformSeconds = 0.0;
	};

	static bool TickBridge(float DeltaTime);
	static void ProcessIncomingConnections();
	static void DrainAndClosePendingSockets(bool bForceCloseAll);
	static void ExecuteOneDeferredJump();
};
