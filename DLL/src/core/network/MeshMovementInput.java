public final class MeshMovementInput extends bev {
    public MeshMovementInput(avh settings) {
        super(settings);
    }

    private static native void onUpdate(Object input);

    @Override
    public void a() {
        super.a();
        onUpdate(this);
    }
}
