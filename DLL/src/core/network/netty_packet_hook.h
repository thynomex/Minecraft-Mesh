#pragma once

class NettyPacketHook {
public:
    static bool SetTransactionDelay(int delayMs);
    static void Disable();
};
