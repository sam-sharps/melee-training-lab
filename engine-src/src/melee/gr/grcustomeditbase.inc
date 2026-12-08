/* Base reshape edits the playable top, not the recovery geometry. This policy
 * uses source collision and explicit base ownership; floor-only platforms and
 * unrelated wall/hazard pieces retain their existing editing behavior. */
#define BASE_LEDGE_MARGIN 5.0f
#define BASE_FIXED_TOLERANCE (16 * GRCES_EPSILON)
static int base_protected(const GrCustomEditModel* m)
{
    return outline_active(m) && m->shape_mixed_outline &&
        (m->stage.items[m->stage.primary].flags & GRCEM_IS_BASE);
}
static int base_junction(const GrCustomEditModel* m, int point)
{
    return !!(m->shape_junctions[point/8] & (1U << (point%8)));
}
static void base_outline_cache(GrCustomEditModel* m)
{
    unsigned char floor[(GRCEM_OUTLINE_POINTS+7)/8], other[(GRCEM_OUTLINE_POINTS+7)/8];
    int i, floor_count=0, other_count=0;
    memset(floor,0,sizeof(floor));memset(other,0,sizeof(other));
    for (i=0;i<m->outline.segment_count;++i) {
        const GrCustomEditOutlineSegment* edge=&m->outline.segments[i];
        unsigned char* bits=edge->kind==GRCECK_FLOOR?floor:other;
        bits[edge->a/8]|=(unsigned char)(1U<<(edge->a%8));
        bits[edge->b/8]|=(unsigned char)(1U<<(edge->b%8));
        if (edge->kind==GRCECK_FLOOR) ++floor_count; else ++other_count;
    }
    for (i=0;i<(GRCEM_OUTLINE_POINTS+7)/8;++i) m->shape_junctions[i]=floor[i]&other[i];
    m->shape_mixed_outline=floor_count && other_count;
}
static void base_metrics(const GrCustomEditModel* m, float* width, float* height)
{
    const GrCustomEditModelItem* item = &m->stage.items[m->stage.primary];
    *width = absf((item->max_x-item->min_x)*item->scale_x);
    *height = absf((item->max_y-item->min_y)*item->scale_y);
}
static int base_source_editable(const GrCustomEditModel* m, float x, float y)
{
    float width, height;
    int i, floor = 0;
    if (!base_protected(m)) return 1;
    base_metrics(m, &width, &height);
    for (i=0;i<m->outline.segment_count;++i) {
        const GrCustomEditOutlineSegment* edge = &m->outline.segments[i];
        const GrCustomEditOutlinePoint *a = &m->outline.points[edge->a], *b = &m->outline.points[edge->b];
        float dx=b->x-a->x, dy=b->y-a->y, length=dx*dx+dy*dy, t;
        if (edge->kind != GRCECK_FLOOR || length <= 0) continue;
        t=clampf(((x-a->x)*dx+(y-a->y)*dy)/length,0,1);
        if (absf(x-a->x-t*dx)<=GRCES_EPSILON && absf(y-a->y-t*dy)<=GRCES_EPSILON) floor=1;
    }
    if (!floor) return 0;
    for (i=0;i<m->outline.point_count;++i) if (base_junction(m,i)) {
        float dx=(x-m->outline.points[i].x)*width, dy=(y-m->outline.points[i].y)*height;
        if (dx*dx+dy*dy <= BASE_LEDGE_MARGIN*BASE_LEDGE_MARGIN+0.0001f) return 0;
    }
    return 1;
}
static int base_locked_edge(const void* context,
    const GrCustomEditShapePoint* a,const GrCustomEditShapePoint* b)
{
    const GrCustomEditModel* m=(const GrCustomEditModel*)context;
    return outline_contains_source(m,a->source_x,a->source_y) &&
        outline_contains_source(m,b->source_x,b->source_y) &&
        outline_contains_source(m,(a->source_x+b->source_x)*.5f,(a->source_y+b->source_y)*.5f);
}
static int shape_improve(const GrCustomEditModel* m,GrCustomEditShape* shape,float width,float height)
{
    return grCustomEditShapeImproveTopologyConstrained(shape,width,height,
        base_protected(m)?base_locked_edge:NULL,m);
}
static float base_area(float ax,float ay,float bx,float by,float cx,float cy)
{ return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax); }
/* Replace a crossing diagonal when the two fields are equivalent. Protected
 * source boundaries do not cross one another, so an earlier boundary chain
 * cannot be removed by this operation. */
static int base_flip_crossing(GrCustomEditShape* shape,int triangle,int edge,
    float ax,float ay,float bx,float by)
{
    GrCustomEditShapeTriangle* t=&shape->triangles[triangle];
    unsigned char ids[3],a,b,c,d,other[3];
    int j,k;
    ids[0]=t->a;ids[1]=t->b;ids[2]=t->c;
    a=ids[edge];b=ids[(edge+1)%3];c=ids[(edge+2)%3];
    for(j=0;j<shape->triangle_count;++j)if(j!=triangle) {
        GrCustomEditShapeTriangle* u=&shape->triangles[j];
        const GrCustomEditShapePoint *pa,*pb,*pc,*pd;
        float ca,da,abx,aby,cdx,cdy,acx,acy,den,f,g,tolerance;
        other[0]=u->a;other[1]=u->b;other[2]=u->c;
        for(k=0;k<3;++k)if(other[k]==b && other[(k+1)%3]==a)break;
        if(k==3)continue;
        d=other[(k+2)%3];pa=&shape->points[a];pb=&shape->points[b];pc=&shape->points[c];pd=&shape->points[d];
        ca=base_area(ax,ay,bx,by,pc->source_x,pc->source_y);
        da=base_area(ax,ay,bx,by,pd->source_x,pd->source_y);
        tolerance=GRCES_EPSILON*(float)sqrt((bx-ax)*(bx-ax)+(by-ay)*(by-ay));
        if(ca*da<0 && absf(ca)>tolerance && absf(da)>tolerance)return 0;
        if(base_area(pc->source_x,pc->source_y,pd->source_x,pd->source_y,pb->source_x,pb->source_y)<=GRCES_MIN_AREA ||
           base_area(pd->source_x,pd->source_y,pc->source_x,pc->source_y,pa->source_x,pa->source_y)<=GRCES_MIN_AREA ||
           base_area(pc->target_x,pc->target_y,pd->target_x,pd->target_y,pb->target_x,pb->target_y)<=GRCES_MIN_AREA ||
           base_area(pd->target_x,pd->target_y,pc->target_x,pc->target_y,pa->target_x,pa->target_y)<=GRCES_MIN_AREA)return 0;
        abx=pb->source_x-pa->source_x;aby=pb->source_y-pa->source_y;
        cdx=pd->source_x-pc->source_x;cdy=pd->source_y-pc->source_y;
        acx=pc->source_x-pa->source_x;acy=pc->source_y-pa->source_y;
        den=abx*cdy-aby*cdx;if(den==0)return 0;
        f=(acx*cdy-acy*cdx)/den;g=(acx*aby-acy*abx)/den;
        if(f<0 || f>1 || g<0 || g>1 ||
           absf(pa->target_x+f*(pb->target_x-pa->target_x)-pc->target_x-g*(pd->target_x-pc->target_x))>GRCES_EPSILON ||
           absf(pa->target_y+f*(pb->target_y-pa->target_y)-pc->target_y-g*(pd->target_y-pc->target_y))>GRCES_EPSILON)return 0;
        t->a=c;t->b=d;t->c=b;u->a=d;u->b=c;u->c=a;return 1;
    }
    return 0;
}
/* Materialize genuine crossings only. Roundoff makes two aligned source
 * edges appear to intersect at arbitrary positions; their endpoints already
 * constrain the entire interval. The final raw-cut check below remains the
 * authority for protected geometry. */
static int base_prepare_line(GrCustomEditShape* shape,
    float ax,float ay,float bx,float by)
{
    float dx=bx-ax,dy=by-ay,length=(float)sqrt(dx*dx+dy*dy);
    int status,pass,i,k,inserted;
    status=grCustomEditShapeEnsureSource(shape,ax,ay,NULL);
    if(status!=1)return status;
    status=grCustomEditShapeEnsureSource(shape,bx,by,NULL);
    if(status!=1)return status;
    for(pass=0;pass<GRCES_MAX_TRIANGLES*3;++pass) {
        inserted=0;
        for(i=0;i<shape->triangle_count && !inserted;++i) {
            const GrCustomEditShapeTriangle* t=&shape->triangles[i];
            unsigned char ids[3];ids[0]=t->a;ids[1]=t->b;ids[2]=t->c;
            for(k=0;k<3 && !inserted;++k) {
                const GrCustomEditShapePoint *p=&shape->points[ids[k]],*q=&shape->points[ids[(k+1)%3]];
                float pa=dx*(p->source_y-ay)-dy*(p->source_x-ax);
                float qa=dx*(q->source_y-ay)-dy*(q->source_x-ax);
                float u,x,y,t0;
                int count=shape->point_count;
                if(!((pa>GRCES_EPSILON*length && qa<-GRCES_EPSILON*length) ||
                     (qa>GRCES_EPSILON*length && pa<-GRCES_EPSILON*length)))continue;
                u=pa/(pa-qa);x=p->source_x+u*(q->source_x-p->source_x);y=p->source_y+u*(q->source_y-p->source_y);
                t0=((x-ax)*dx+(y-ay)*dy)/(length*length);
                if(t0<=GRCES_EPSILON || t0>=1-GRCES_EPSILON)continue;
                if(base_flip_crossing(shape,i,k,ax,ay,bx,by)){inserted=1;continue;}
                status=grCustomEditShapeEnsureSource(shape,x,y,NULL);
                if(status!=1)return status;
                if(shape->point_count==count)return 0;
                inserted=1;
            }
        }
        if(!inserted)return 1;
    }
    return -1;
}
/* A protected interval is a complete source curve, not just its endpoints.
 * Cutting at every cage cell proves identity throughout each affine fragment.
 * During preparation these same cuts become fixed controls and constrained
 * edge chains, so the solver can move the top without bowing the underside. */
static int base_interval(const GrCustomEditShape* shape, GrCustomEditShape* prepare,
    float ax,float ay,float bx,float by)
{
    float cuts[GRCES_LINE_CUTS];
    int i,count=grCustomEditShapeLineCuts(shape,ax,ay,bx,by,cuts);
    if (!count) return 0;
    for (i=0;i<count;++i) {
        float x=ax+(bx-ax)*cuts[i], y=ay+(by-ay)*cuts[i], tx,ty;
        if (!grCustomEditShapeMap(shape,x,y,&tx,&ty) ||
            absf(tx-x)>BASE_FIXED_TOLERANCE || absf(ty-y)>BASE_FIXED_TOLERANCE) return 0;
    }
    return prepare?base_prepare_line(prepare,ax,ay,bx,by):1;
}
static int base_protected_geometry(const GrCustomEditModel* m,
    const GrCustomEditShape* shape, GrCustomEditShape* prepare)
{
    float width,height;
    int i,j,status;
    if (!base_protected(m)) return 1;
    base_metrics(m,&width,&height);
    for (i=0;i<m->outline.segment_count;++i) {
        const GrCustomEditOutlineSegment* edge=&m->outline.segments[i];
        const GrCustomEditOutlinePoint *a=&m->outline.points[edge->a], *b=&m->outline.points[edge->b];
        if (edge->kind!=GRCECK_FLOOR) {
            status=base_interval(prepare?prepare:shape,prepare,a->x,a->y,b->x,b->y);
            if (status!=1) return status;
        } else for (j=0;j<m->outline.point_count;++j) if (base_junction(m,j)) {
            const GrCustomEditOutlinePoint* p=&m->outline.points[j];
            float dx=(b->x-a->x)*width,dy=(b->y-a->y)*height;
            float qx=(a->x-p->x)*width,qy=(a->y-p->y)*height;
            float length=dx*dx+dy*dy, projection, distance, half, lo,hi;
            if (length<=0) continue;
            projection=-(qx*dx+qy*dy)/length;
            distance=qx*qx+qy*qy-projection*projection*length;
            if (distance>=BASE_LEDGE_MARGIN*BASE_LEDGE_MARGIN) continue;
            half=(float)sqrt((BASE_LEDGE_MARGIN*BASE_LEDGE_MARGIN-maxf(0,distance))/length);
            lo=maxf(0,projection-half);hi=minf(1,projection+half);
            if (hi-lo<=GRCES_EPSILON) continue;
            status=base_interval(prepare?prepare:shape,prepare,
                a->x+(b->x-a->x)*lo,a->y+(b->y-a->y)*lo,
                a->x+(b->x-a->x)*hi,a->y+(b->y-a->y)*hi);
            if (status!=1) return status;
        }
    }
    return 1;
}
static int base_floor_valid(const GrCustomEditModel* m,const GrCustomEditShape* shape)
{
    const GrCustomEditModelItem* item=&m->stage.items[m->stage.primary];
    float width=item->max_x-item->min_x,height=item->max_y-item->min_y;
    int i,j;
    if (!base_protected(m)) return 1;
    for (i=0;i<m->outline.segment_count;++i) {
        const GrCustomEditOutlineSegment* edge=&m->outline.segments[i];
        const GrCustomEditOutlinePoint *a=&m->outline.points[edge->a],*b=&m->outline.points[edge->b];
        float cuts[GRCES_LINE_CUTS];
        int count;
        if (edge->kind!=GRCECK_FLOOR) continue;
        count=grCustomEditShapeLineCuts(shape,a->x,a->y,b->x,b->y,cuts);
        if (!count) return 0;
        for (j=1;j<count;++j) {
            float t=(cuts[j-1]+cuts[j])*.5f,affine[6],nx,ny;
            GrCustomEditModelPoint normal;
            int cell=grCustomEditShapeFindCell(shape,a->x+(b->x-a->x)*t,a->y+(b->y-a->y)*t,0);
            if (cell<0 || !grCustomEditShapeCellAffine(shape,(unsigned int)cell,affine)) return 0;
            /* Positive field determinant is already guaranteed. Omitting its
             * common positive factor preserves this dominant-axis test. */
            nx=-affine[3]*height/width/item->scale_x;
            ny=affine[0]/item->scale_y;
            normal=rotate(nx,ny,item->rotation);
            if (normal.y<=0 || normal.y+GRCES_EPSILON<absf(normal.x)) return 0;
        }
    }
    return 1;
}
static int base_kinds_valid(const GrCustomEditModel* m)
{
    const GrCustomEditCollisionKinds* kinds;
    unsigned int i;
    int j;
    if (!base_protected(m)) return 1;
    kinds=grCustomEditModelGetCollisionKinds(m,m->stage.primary);
    if (!kinds) return 1;
    for (i=0;i<kinds->count;++i) {
        for (j=0;j<m->outline.segment_count;++j)
            if (m->outline.segments[j].line_id==kinds->entries[i].line_id) break;
        if (j==m->outline.segment_count ||
            m->outline.segments[j].kind!=kinds->entries[i].kind) return 0;
    }
    return 1;
}
static GrCustomEditModelError base_candidate_error(const GrCustomEditModel* m,
    const GrCustomEditShape* shape)
{
    if (!base_kinds_valid(m)) return GRCEM_RESET_BASE_SHAPE;
    if (!base_protected_geometry(m,shape,NULL)) return GRCEM_PROTECTED_BASE;
    if (!base_floor_valid(m,shape)) return GRCEM_BASE_FLOOR;
    return GRCEM_OK;
}
