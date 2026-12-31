// A continuous flight from the roof to the twin towers. Cubic control
// points are 19/3 beats apart. Comments mark the original camera clock.
// The first and last are tangent handles.
//   x, height, z (4 metres), yaw, pitch, roll,
//   butterfly x and y relative to the frame centre, wingspan.
static void flight(double b) {
    static const signed char path[][9]={
        // Hold a straight line east of the tracks until the city
        // has emerged. Position across the station is in four-metre units.
        // Enter over the held rooftop. The camera waits for the
        // butterfly to hover clear of the coat, change and take off again.
        {58,43,-127,-5,-3,0,127,21,8},
        {58,43,-127,-5,-3,0,127,21,8},
        {58,43,-127,-5,-3,0,127,0,13},
        {58,43,-127,-5,-3,0,36,-55,18},
        {48,43,-126,-5,-3,0,76,30,31},
        {38,43,-122,-5,-3,0,-28,-4,27},
        {28,43,-112,-5,-3,0,21,39,15},
        // 216  Tilt down over the platforms before the west exit.
        {10,34,-100,-9,-19,4,63,6,23},
        {-9,16,-91,-4,-24,-4,24,-33,19},
        // 224  Headlights below the bridges
        {0,2,-65,3,1,0,-23,23,34},
        {-1,1,-5,-2,2,2, 39,18,20},
        {1,1,55,1,1,-2, 63,-16,29},
        // 236  Park avenue
        {6,1,90,19,1,-9, -12,18,41},
        {46,1,91,44,3,-4, -53,-35,25},
        {49,2,46,51,6,3, -23,12,15},
        {46,14,4,62,4,-7,55,40,26},
        // 252  Higashi-dori
        {6,24,-1,76,-5,4,16,-33,34},
        {-3,22,-31,62,0,9, -41,19,15},
        // 260  Cocoon orbit
        {-6,18,-56,32,8,8, -67,-37,24},
        {6,32,-73,4,0,4,26,-18,30},
        {27,42,-60,-17,-7,0,56,24,21},
        {23,49,-38,-36,-18,8, 8,7,15},
        {1,30,-30,-51,-10,7, -41,-32,32},
        // 280  Through the towers to the assembly
        {-1,9,1,-50,-1,2, 5,-26,27},
        {1,7,28,-63,2,9,62,16,15},
        {-25,20,31,-74,1,-4,36,-39,19},
        {-55,37,30,-86,-7,6,-21,-16,34},
        // 296  Over the NS Building
        {-75,48,41,-94,-10,-6,-54,34,25},
        {-60,50,70,-79,-12,-11,-28,16,16},
        {-43,58,89,-66,-14,-4, 34,-29,24},
        // 308  Twin crowns
        {-16,68,92,-50,-16,-2, 69,-18,38},
        {8,57,74,-38,-14,3, 10,9,19},
        {7,43,36,-44,-10,6, -34,23,15},
        // 320  Down the central canyon
        {0,23,15,-50,-4,4, -7,-28,21},
        {-1,11,-22,-53,4,-5, 60,19,31},
        {-2,16,-67,-49,-9,1, 14,-8,17},
        // 332  Turn back at the station
        {2,19,-92,-66,-12,8, -47,-38,34},
        {-22,24,-89,-94,3,4, -24,27,25},
        {-46,23,-65,-102,1,-6, 47,2,16},
        {-52,26,-31,-100,-4,1,18,-29,26},
        // 348  Sweep north into the centre lane
        {-51,18,-4,-85,-7,-5,-44,10,37},
        {-18,12,-1,-80,-3,2,-12,-6,20},
        {1,6,10,-99,3,5,56,-15,18},
        {0,5,68,-101,3,1,22,17,29},
        // 364  Follow the butterfly into the park
        {-9,2,98,-105,-3,-2,-35,-2,23},
        {-15,2,105,-97,-3,0,-40,22,21},
        {-23,3,108,-83,2,1,29,19,28},
        {-31,4,111,-62,15,1,45,-12,23},
        // 380  Hold the upward view. Only the butterfly climbs away.
        {-33,5,113,-53,19,0,-19,10,31},
        {-33,5,113,-53,19,0,4,-33,13},
        {-33,5,113,-53,19,0,-3,-83,4},
        {-33,5,113,-53,19,0,9,-125,1},
        {-33,5,113,-53,19,0,9,-125,1},
        {-33,5,113,-53,19,0,9,-125,1},
    };
    // Two lead-in intervals before the 48-interval flight at beat 216.
    float t=(3*b-610)/19;
    int i=(int)t;
    t-=i;
    float v[9],slope[9];
    for(int c=0;c<9;c++) {
        const signed char (*p)[9]=path+i;
        float a=p[0][c],x=p[1][c],y=p[2][c],d=p[3][c];
        float u=2*a-5*x+4*y-d,w=3*(x-y)+d-a;
        v[c]=x+.5f*t*(y-a+t*(u+t*w));
        slope[c]=.5f*(y-a+t*(2*u+3*t*w));
    }
    uniforms[0]=(Vec){v[0]/16,v[1]/16,v[2]/16,v[3]/16};
    // Turn the thorax along the tangent of the drifting figure eight.
    // The city shader projects both wings around this moving hinge.
    float f=b*1.09f;
    uniforms[1]=(Vec){v[4]/32,v[5]/32,0,96-slope[7]-57*cosf(f*2)};
    uniforms[2]=(Vec){960+8*v[6]+38*sinf(f),408+4*v[7]+26*sinf(f*2),
                3.75f*v[8],2*slope[6]+41*cosf(f)};
}
static float secondVerse(double song) {
    if(song<226) {
        ending(song-12);
        // Use the same painted wings as the floor scene. Animate the flight
        // every frame, then hold one cel for a second before three flashes.
        int n=tick(song);
        if(n<802) {
            float travel=ease((214.5-song)/5.5);
            float lift=square(clamp((song-219.45)/1.1));
            butterfly(1088+944*travel+89*lift,700-travel*(324+113*sinf(2.18f*song))-39*lift,
                      1.45f,song<214.5?song:214.5,-1,1);
            return n<788 || (n<794 && (n&1)) ? 0 : song;
        }
    }
    else {
        heldDrawing=0;
        rect(0,0,1920,1080,0);
        markTime(1);
    }
    flight(song);
    return song;
}
