#ifndef CC_STOCK5510_GT911_LOGIC_H
#define CC_STOCK5510_GT911_LOGIC_H
#include <stdint.h>
enum { CANVAS_TOP=67, CANVAS_BOTTOM=415, TARGET_COUNT=5 };
typedef struct { unsigned x, y; } Point;
static const Point spots[TARGET_COUNT]={{65,116},{734,116},{65,367},{734,367},{399,239}};
typedef struct { Point prev; uint32_t last; unsigned down, hits; } Draw;
typedef struct { Point from, to; unsigned ink, linked, new_hits; } Stroke;

static inline int gt_map(unsigned raw_x,unsigned raw_y,Point *p)
{
    if (raw_x>=480 || raw_y>800) return 0;
    /* Vendor hot path: x=800-raw_y, y=raw_x. Clamp the one 800 edge. */
    p->x=raw_y ? 800-raw_y : 799;
    p->y=raw_x;
    return 1;
}
static inline unsigned difference(unsigned a, unsigned b){return a>b ? a-b : b-a;}
static inline Stroke gt_stroke(Draw *s,uint32_t now,unsigned fresh,unsigned count,unsigned x,unsigned y)
{
    Stroke r={0};
    if (s->down && now-s->last>250U) s->down=0;
    if (!fresh) return r;
    if (count!=1 || !gt_map(x,y,&r.to) ||
        r.to.y<CANVAS_TOP || r.to.y>CANVAS_BOTTOM) {
        s->down=0; return r;
    }
    r.ink=1;
    r.linked=s->down && difference(s->prev.x,r.to.x)<=150 &&
                       difference(s->prev.y,r.to.y)<=150;
    r.from=r.linked ? s->prev : r.to;
    for (unsigned i=0;i<TARGET_COUNT;++i)
        if (difference(spots[i].x,r.to.x)<=25 && difference(spots[i].y,r.to.y)<=25)
            r.new_hits |= 1U<<i;
    r.new_hits &= ~s->hits;
    s->hits |= r.new_hits; s->prev=r.to; s->down=1; s->last=now;
    return r;
}
#endif
