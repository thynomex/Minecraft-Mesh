package mesh;

import io.netty.channel.ChannelDuplexHandler;
import io.netty.channel.ChannelHandlerContext;
import io.netty.channel.ChannelPromise;
import java.util.concurrent.TimeUnit;

public final class NettyPacketHookV3 extends ChannelDuplexHandler {
    public static volatile boolean enabled = false;
    public static volatile int transactionDelayMs = 0;

    private static native boolean shouldDelay(Object packet);
    private static native boolean onPacketWrite(ChannelHandlerContext ctx, Object packet);

    @Override
    public void write(final ChannelHandlerContext ctx, final Object msg, final ChannelPromise promise) throws Exception {
        onPacketWrite(ctx, msg);

        if (enabled && transactionDelayMs > 0 && shouldDelay(msg)) {
            final int delay = transactionDelayMs;
            ctx.executor().schedule(() -> ctx.write(msg, promise), delay, TimeUnit.MILLISECONDS);
            return;
        }

        super.write(ctx, msg, promise);
    }
}
