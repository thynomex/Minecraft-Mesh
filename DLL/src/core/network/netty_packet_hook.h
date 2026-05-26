#pragma once

class NettyPacketHook {
public:
    static bool EnsureInstalled();
    static bool SetTransactionDelay(int delayMs);
    static void Disable();
};
