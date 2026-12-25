#if defined RA_TOUCH_FT5XX6

#include "display/ft5xx6_touch.h"
#include <Wire.h>

extern ts_t ts;
extern config_t configuration;

bool FT5xx6_Touch::begin() {
    Wire.begin();
    ft.begin(Wire, FT5XX6_UNUSED_PIN, NULL);
    ft.setMode(FT5xx6_Mode_Polling);
    return true;
}

uint8_t FT5xx6_Touch::touched() {
    ft.update();
    if (ft.newTouch) {
        FT5xx6_TouchRecord_TypeDef rec = ft.read();
        numTouches = rec.numTouches;
        if (numTouches > 0) {
            // uint16_t rawX = rec.t1x;
            // uint16_t rawY = rec.t1y;
               
 //#if defined ...
         ts.p.x = (rec.t1x) / 2;
         ts.p.y = (rec.t1y) / 2;
         const int16_t more[3][2] = { { rec.t2x, rec.t2y }, { rec.t3x, rec.t3y }, { rec.t4x, rec.t4y } };
         for (uint8_t i = 0; i < 3; i++) {
             touch_more[i].x = more[i][0] / 2;
             touch_more[i].y = more[i][1] / 2;
         }
// #else
//         ts.p.x = (800 - rec.t1x) / 2;
//         ts.p.y = (480 - rec.t1y) / 2;
// #endif
        }
    }
    return numTouches;
}

TS_Point FT5xx6_Touch::getPoint() {
    return TS_Point(ts.p.x, ts.p.y);
}

// Global instance
FT5xx6_Touch touch;
#endif