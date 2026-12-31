// Film registration in 1920 x 1080 pixels. Address it by frame, including
// when stepping back or seeking. The motion is shared by the title cel,
// the artwork and the photographic passes.
static int gateKey(unsigned n) {
    unsigned x=n*2654435769u;
    return (int)(((x^(x>>13))*2246822519u)>>24)-128;
}

static float gateWeave(unsigned frame) {
    unsigned k=frame/5;
    int t=(int)(frame%5);
    // Slow weave over five frames with a smaller frame-by-frame component.
    return ((5-t)*gateKey(k)+t*gateKey(k+1)+2*gateKey(frame+777)
            +gateKey(frame+778))*(1.f/512);
}
