/* Switch replay tapes at a tick boundary. All source inputs and checkpoints
 * are trainer-owned memory. Only lab_restore() installs state in Melee. */
#define LAB_RECENT_STATES 4
#define LAB_BRANCH_POINTS 8
#define LAB_BRANCH_SLOTS (LAB_BRANCH_POINTS+1)
#define LAB_STATE_PATH 2048
typedef struct {
    int first,last,authority,stage;
    size_t count;
    LabFrame* pads;
    uint32_t* seeds;
    LabProcessed* processed;
    LabPrestate* pre;
    LabStage* stages;
} LabTape;

typedef struct {
    LabCheckpoint checkpoint;
    LabFrame* inputs;
    LabExtra* extras;
    char* observations;
    uint32_t observation_size;
    char key[LAB_STATE_PATH];
    uint64_t used, next_write;
    bool persisted;
} LabTapeState;

static struct {
    char directory[LAB_STATE_PATH], cache[LAB_STATE_PATH], world[128];
    bool initialized;
    LabTapeState recent[LAB_RECENT_STATES];
    uint64_t clock;
    LabCheckpoint branches[LAB_BRANCH_SLOTS];
    struct {
        char path[LAB_STATE_PATH];
        int wanted, stored;
        bool probed, rejected;
        uint64_t next_write;
        LabTapeState image;
    } prefix[2];
    int points[LAB_BRANCH_POINTS], point_count;
} tapes;

static bool lab_read_line_at(const char* dir,const char* name,char* value,size_t capacity)
{
    char path[LAB_STATE_PATH];
    int length=snprintf(path,sizeof path,"%s/%s",dir,name);
    if(length<=0 || (size_t)length>=sizeof path)return false;
    FILE* f=fopen(path,"rb");
    if(!f)return false;
    bool ok=fgets(value,(int)capacity,f)!=NULL && !ferror(f);
    if(ok && !strchr(value,'\n') && !feof(f))ok=false;
    fclose(f);
    if(!ok){value[0]=0;return false;}
    value[strcspn(value,"\r\n")]=0;
    return value[0]!=0;
}

static void lab_read_points(void)
{
    tapes.point_count=0;
    FILE* f=lab_file("branch-points.txt","rb");
    if(!f)return;
    int frame;
    while(tapes.point_count<LAB_BRANCH_POINTS && fscanf(f,"%d",&frame)==1){
        if(frame>=lab.first && frame<=lab.last)tapes.points[tapes.point_count++]=frame;
    }
    fclose(f);
}

static void lab_checkpoint_branch_point(void)
{
    if(!lab.pristine || !*tapes.cache)return;
    int index=-1;
    for(int i=0;i<tapes.point_count;i++)
        if(lab.frame==tapes.points[i]){index=i;break;}
    if(index<0 && lab.frame==tapes.prefix[0].wanted)index=LAB_BRANCH_POINTS;
    if(index<0)return;
    LabCheckpoint* slot=NULL;
    for(int j=0;j<LAB_BRANCH_SLOTS;j++){
        LabCheckpoint* cp=&tapes.branches[j];
        if(cp->valid && cp->frame==lab.frame)return;
        if(!slot && !cp->valid)slot=cp;
    }
    if(!slot)slot=&tapes.branches[index];
    lab_take(slot);
}

static LabTape lab_detach_tape(void)
{
    LabTape tape={lab.first,lab.last,lab.authority_through,lab.stage_through,lab.count,
                  lab.timeline,lab.seeds,lab.processed,lab.prestate,lab.stages};
    lab.timeline=NULL;lab.seeds=NULL;lab.processed=NULL;lab.prestate=NULL;lab.stages=NULL;lab.count=0;
    return tape;
}
static void lab_install_tape(LabTape t)
{
    lab.first=t.first;lab.last=t.last;lab.authority_through=t.authority;lab.stage_through=t.stage;
    lab.count=t.count;lab.timeline=t.pads;lab.seeds=t.seeds;lab.processed=t.processed;
    lab.prestate=t.pre;lab.stages=t.stages;
}
static void lab_free_tape(LabTape t)
{
    free(t.pads);free(t.seeds);free(t.processed);free(t.pre);free(t.stages);
}

static bool lab_equal_stage(const LabTape* a,const LabTape* b,size_t i)
{
    int frame=a->first+(int)i;
    const LabStage* left=a->stages && frame<=a->stage ? &a->stages[i] : NULL;
    const LabStage* right=b->stages && frame<=b->stage ? &b->stages[i] : NULL;
    const LabStage neutral={{NAN,NAN},-1,-1,-1};
    return memcmp(left?left:&neutral,right?right:&neutral,sizeof neutral)==0;
}

/* Compare the occupied fighter slots and the authority windows actually used
 * by the simulator. Unoccupied slots contain irrelevant telemetry, and a
 * missing processed-input/prestate row uses the native input path. */
static int lab_common_frame(const LabTape* a,const LabTape* b,int through)
{
    int limit=SDL_min(through, SDL_min(a->last,b->last));
    for(int frame=a->first;frame<=limit;frame++){
        size_t i=(size_t)(frame-a->first);
        if(!lab_equal_stage(a,b,i)){
            /* Fountain's platform interpolation looks one tick ahead. */
            return SDL_max(a->first-1,frame-2);
        }
        bool sa=a->seeds && frame<=a->authority, sb=b->seeds && frame<=b->authority;
        if(sa!=sb || (sa && a->seeds[i]!=b->seeds[i]))return frame-1;
        for(int p=0;p<4;p++){
            if(!lab.port_present[p])continue;
            if(memcmp(&a->pads[i].ports[p],&b->pads[i].ports[p],sizeof(LabPad)))return frame-1;
            size_t index=i*4+p;
            const LabProcessed* ap=a->processed? &a->processed[index]:NULL;
            const LabProcessed* bp=b->processed? &b->processed[index]:NULL;
            bool va=ap && isfinite(ap->x),vb=bp && isfinite(bp->x);
            if(va!=vb || (va && memcmp(ap,bp,sizeof *ap)))return frame-1;
            if(!lab.assist)continue;
            const LabPrestate* ax=a->pre && frame<=a->authority ? &a->pre[index]:NULL;
            const LabPrestate* bx=b->pre && frame<=b->authority ? &b->pre[index]:NULL;
            va=ax && isfinite(ax->x) && isfinite(ax->y);
            vb=bx && isfinite(bx->x) && isfinite(bx->y);
            if(va!=vb || (va && memcmp(ax,bx,sizeof *ax)))return frame-1;
        }
    }
    /* At the comparison boundary an interpolated height is already the next
     * frame's value. That frame may also be absent at the end of a tape. */
    if(limit>=a->first && a->stages && b->stages){
        int next=limit+1;size_t i=(size_t)(next-a->first);
        for(int side=0;side<2;side++){
            if(!isfinite(a->stages[i-1].fod[side]) || limit>a->stage)continue;
            float cur=a->stages[i-1].fod[side];
            float ah=i<a->count && next<=a->stage ? a->stages[i].fod[side] : cur;
            float bh=i<b->count && next<=b->stage ? b->stages[i].fod[side] : cur;
            if(memcmp(&ah,&bh,sizeof ah))return limit-1;
        }
    }
    return limit;
}

static bool lab_clean_boundary(void)
{
    return lab.ready && lab.initial.valid && lab.paused && !lab.seeking &&
           lab.pristine && !lab.recording && !lab_pad_edit_count &&
           (!review.retained || review.fork_port<0) && lab.controlled<0 &&
           lab.attempt_length==(size_t)(lab.frame-lab.first+1);
}

static void lab_drop_image(LabTapeState* state)
{
    free(state->checkpoint.data.buf);free(state->inputs);free(state->extras);free(state->observations);
    memset(state,0,sizeof *state);
}
static LabTapeState* lab_image_slot(const char* key)
{
    LabTapeState* oldest=&tapes.recent[0];
    for(int i=0;i<LAB_RECENT_STATES;i++){
        LabTapeState* s=&tapes.recent[i];
        if(!strcmp(s->key,key))return s;
        if(s->used<oldest->used)oldest=s;
    }
    return oldest;
}

/* observed.csv is the fidelity evidence for all clean ticks. Keep the actual
 * prefix with the image; subsequent inspections must see the same history as
 * a replay run from its start, including the restored target itself. */
static char* lab_observed_prefix(int frame,uint32_t* length)
{
    *length=0;
    if(!lab.observed)return NULL;
    fflush(lab.observed);
    FILE* f=lab_file("observed.csv","rb");
    if(!f)return NULL;
    bool ok=fseek(f,0,SEEK_END)==0;
    long size=ok?ftell(f):-1;
    ok=size>0 && (uint64_t)size<=UINT32_MAX && fseek(f,0,SEEK_SET)==0;
    char* data=ok?malloc((size_t)size+1):NULL;
    if(!data || fread(data,1,size,f)!=(size_t)size){free(data);fclose(f);return NULL;}
    fclose(f);
    data[size]=0;
    char* row=strchr(data,'\n');
    if(!row){free(data);return NULL;}
    row++;
    while(*row && strtol(row,NULL,10)<=frame){
        char* end=strchr(row,'\n');
        if(!end)break;
        row=end+1;
    }
    *length=(uint32_t)(row-data);
    return data;
}

static bool lab_capture_image(LabTapeState* s)
{
    size_t n=lab.attempt_length;
    LabFrame* inputs=n?malloc(n*sizeof *inputs):NULL;
    LabExtra* extras=n?malloc(n*sizeof *extras):NULL;
    if(n && (!inputs || !extras)){free(inputs);free(extras);return false;}
    uint32_t obs_size;
    char* observations=lab_observed_prefix(lab.frame,&obs_size);
    if(!observations){free(inputs);free(extras);return false;}
    lab_take(&s->checkpoint);
    if(!s->checkpoint.valid){free(inputs);free(extras);free(observations);return false;}
    memcpy(inputs,lab.attempt,n*sizeof *inputs);memcpy(extras,lab.extra,n*sizeof *extras);
    free(s->inputs);free(s->extras);free(s->observations);
    s->inputs=inputs;s->extras=extras;s->observations=observations;s->observation_size=obs_size;
    SDL_strlcpy(s->key,tapes.cache,sizeof s->key);
    s->used=++tapes.clock;s->next_write=0;s->persisted=false;
    return true;
}

typedef struct {
    char magic[8], world[128], key[256];
    int32_t first,frame,stage_through,corrected,first_corrected,last_corrected;
    uint32_t count,observations,crc,reflections[4];
} LabStateHeader;

static const char* lab_basename(const char* path)
{
    const char* base=path;
    for(;*path;path++)if(*path=='/' || *path=='\\')base=path+1;
    return base;
}

static uint32_t lab_state_crc(LabStateHeader header,LabTapeState* state)
{
    header.crc=0;
    uint32_t crc=SDL_crc32(0,&header,sizeof header);
    crc=SDL_crc32(crc,state->inputs,(size_t)header.count*sizeof(LabFrame));
    crc=SDL_crc32(crc,state->extras,(size_t)header.count*sizeof(LabExtra));
    return SDL_crc32(crc,state->observations,header.observations);
}

static bool lab_write_image(LabTapeState* image,const Snapshot* initial,const char* world,int first)
{
    LabCheckpoint* c=&image->checkpoint;
    LabStateHeader h={.magic="MLABST03",.first=first,.frame=c->frame,.stage_through=c->stage_through,
                      .corrected=c->corrected,.first_corrected=c->first_corrected,
                      .last_corrected=c->last_corrected,.count=(uint32_t)(c->frame-first+1),
                      .observations=image->observation_size};
    memcpy(h.reflections,c->reflections,sizeof h.reflections);
    SDL_strlcpy(h.world,world,sizeof h.world);
    if(SDL_strlcpy(h.key,lab_basename(image->key),sizeof h.key)>=sizeof h.key)return false;
    h.crc=lab_state_crc(h,image);
    char tmp[LAB_STATE_PATH];
    size_t parent=(size_t)(lab_basename(image->key)-image->key);
    int n=snprintf(tmp,sizeof tmp,"%.*ss-%x-%llx.tmp",(int)parent,image->key,
                   (unsigned)SDL_GetCurrentThreadID(),(unsigned long long)SDL_GetPerformanceCounter());
    if(n<=0 || (size_t)n>=sizeof tmp)return false;
    FILE* f=fopen(tmp,"wb");
    if(!f)return false;
    bool ok=fwrite(&h,sizeof h,1,f)==1 && fwrite(image->inputs,sizeof(LabFrame),h.count,f)==h.count &&
            fwrite(image->extras,sizeof(LabExtra),h.count,f)==h.count &&
            fwrite(image->observations,1,h.observations,f)==h.observations &&
            lab_disk_write(f,initial,&c->data);
    if(fclose(f))ok=false;
    if(ok)ok=SDL_RenamePath(tmp,image->key);
    if(!ok)remove(tmp);
    return ok;
}

static bool lab_read_image(LabTapeState* image,const char* cache,int initial_frame,int target)
{
    FILE* f=fopen(cache,"rb");
    if(!f)return false;
    LabStateHeader h;
    bool ok=fread(&h,sizeof h,1,f)==1 && !memcmp(h.magic,"MLABST03",8) &&
        memchr(h.world,0,sizeof h.world) && !strcmp(h.world,tapes.world) &&
        memchr(h.key,0,sizeof h.key) && !strcmp(h.key,lab_basename(cache)) &&
        h.first==initial_frame && h.frame>=initial_frame && h.frame<=target &&
        h.count==(uint32_t)(h.frame-h.first+1) && h.count<=LAB_MAX_FRAMES &&
        h.observations>0 && h.observations<=1024ULL+h.count*1024ULL;
    if(ok){
        image->inputs=malloc((size_t)h.count*sizeof(LabFrame));
        image->extras=malloc((size_t)h.count*sizeof(LabExtra));
        image->observations=malloc((size_t)h.observations+1);
        ok=image->inputs && image->extras && image->observations &&
           fread(image->inputs,sizeof(LabFrame),h.count,f)==h.count &&
           fread(image->extras,sizeof(LabExtra),h.count,f)==h.count &&
           fread(image->observations,1,h.observations,f)==h.observations &&
           h.crc==lab_state_crc(h,image) &&
           lab_disk_read(f,&lab.initial.data,&image->checkpoint.data) &&
           image->checkpoint.data.frame==h.frame && fgetc(f)==EOF && !ferror(f);
    }
    fclose(f);
    if(!ok){lab_drop_image(image);return false;}
    image->observations[h.observations]=0;
    image->checkpoint.valid=image->checkpoint.original=true;
    image->checkpoint.frame=h.frame;image->checkpoint.stage_through=h.stage_through;
    image->checkpoint.fork_port=image->checkpoint.fork_frame=-1;
    image->checkpoint.corrected=h.corrected;image->checkpoint.first_corrected=h.first_corrected;
    image->checkpoint.last_corrected=h.last_corrected;
    memcpy(image->checkpoint.reflections,h.reflections,sizeof h.reflections);
    image->observation_size=h.observations;SDL_strlcpy(image->key,cache,sizeof image->key);
    image->used=++tapes.clock;image->persisted=true;
    return true;
}

static bool lab_restore_image(LabTapeState* image)
{
    int frame=image->checkpoint.frame;
    size_t n=(size_t)(frame-lab.first+1);
    if(!lab_grow((void**)&lab.attempt,&lab.attempt_capacity,n,sizeof(LabFrame)) ||
       !lab_grow((void**)&lab.extra,&lab.extra_capacity,n,sizeof(LabExtra)))return false;
    review.transition=true;
    bool restored=lab_restore(&image->checkpoint);
    review.transition=false;
    if(!restored)return false;
    if(!lab_prefix_checkpoint(&image->checkpoint)){
        memcpy(lab.attempt,image->inputs,n*sizeof(LabFrame));
        memcpy(lab.extra,image->extras,n*sizeof(LabExtra));
    }
    lab.current=lab.attempt[n-1];
    image->used=++tapes.clock;
    return true;
}

/* Snapshot serialization can take several video frames. Only the simulator
 * copies live memory. One FIFO worker encodes immutable images, and only
 * the main thread publishes completion or decides which checkpoint to use. */
#define LAB_WRITE_SLOTS 6
typedef struct {
    LabTapeState image;
    Snapshot initial;
    char names[MAX_REGIONS][16], world[128];
    int first;
    uint64_t order, elapsed;
    SDL_AtomicInt done;
    SDL_Thread* thread;
    bool success, optional;
} LabWriteJob;
static LabWriteJob lab_writes[LAB_WRITE_SLOTS];
static uint64_t lab_write_order;

static int SDLCALL lab_write_worker(void* opaque)
{
    LabWriteJob* job=opaque;
    uint64_t start=SDL_GetTicks();
    job->success=lab_write_image(&job->image,&job->initial,job->world,job->first);
    job->elapsed=SDL_GetTicks()-start;
    SDL_SetAtomicInt(&job->done,1);
    return 0;
}

static void lab_complete_write(LabWriteJob* job)
{
    LabTapeState* pending=&job->image;
    lab_switch_ms.write=job->elapsed;
    for(int i=0;i<LAB_RECENT_STATES;i++){
        LabTapeState* resident=&tapes.recent[i];
        if(strcmp(resident->key,pending->key))continue;
        bool same=resident->checkpoint.frame==pending->checkpoint.frame;
        if(job->success)resident->persisted=same;
        if(!job->success && same)resident->next_write=SDL_GetTicks()+2000;
    }
    if(job->success && !strcmp(pending->key,tapes.cache)){
        lab_state_saved_frame=pending->checkpoint.frame;
        lab.dirty=true;
    }
    for(int i=0;i<2;i++)if(!strcmp(tapes.prefix[i].path,pending->key)){
        if(job->success){
            tapes.prefix[i].stored=pending->checkpoint.frame;tapes.prefix[i].rejected=false;
        }else tapes.prefix[i].next_write=SDL_GetTicks()+2000;
    }
    lab_drop_image(pending);
    *job=(LabWriteJob){0};
    lab_writes_pending--;lab.dirty=true;
}

static void lab_pump_writes(bool flush)
{
    for(;;){
        LabWriteJob* first=NULL;
        for(int i=0;i<LAB_WRITE_SLOTS;i++){
            LabWriteJob* entry=&lab_writes[i];
            if(entry->order && (!first || entry->order<first->order))first=entry;
        }
        if(!first)return;
        if(!first->thread){
            first->thread=SDL_CreateThread(lab_write_worker,"Melee checkpoint",first);
            if(!first->thread){lab_complete_write(first);continue;}
        }
        if(!flush && !SDL_GetAtomicInt(&first->done))return;
        SDL_WaitThread(first->thread,NULL);
        lab_complete_write(first);
    }
}

static bool lab_submit_write(const LabTapeState* source,bool optional)
{
    size_t count=(size_t)(source->checkpoint.frame-lab.first+1);
    LabWriteJob* job=NULL;
    LabWriteJob* newest=NULL;
    for(int i=0;i<LAB_WRITE_SLOTS;i++){
        LabWriteJob* candidate=&lab_writes[i];
        if(!candidate->order){if(!job)job=candidate;continue;}
        if(!strcmp(candidate->image.key,source->key) && (!newest || candidate->order>newest->order))newest=candidate;
    }
    if(newest && newest->image.checkpoint.frame==source->checkpoint.frame)return true;
    if(!newest && !optional && source->persisted)return true;
    if(!job && !optional){
        /* During rapid navigation a new playhead takes priority over any
         * auxiliary point that has not started writing. */
        for(int i=0;i<LAB_WRITE_SLOTS;i++){
            LabWriteJob* queued=&lab_writes[i];
            if(queued->thread)continue;
            if(queued->optional || !strcmp(queued->image.key,source->key)){
                lab_drop_image(&queued->image);*queued=(LabWriteJob){0};
                lab_writes_pending--;job=queued;break;
            }
        }
        if(!job){
            for(int i=0;i<LAB_WRITE_SLOTS;i++)if(lab_writes[i].thread){
                job=&lab_writes[i];SDL_WaitThread(job->thread,NULL);lab_complete_write(job);break;
            }
        }
    }
    if(!job)return false;
    /* The origin bytes stay immutable for this engine's entire match. The
     * allocator's region labels are scratch space and need private copies. */
    job->initial=lab.initial.data;
    LabTapeState* copy=&job->image;
    copy->checkpoint=source->checkpoint;
    Snapshot* snap=&copy->checkpoint.data;
    snap->buf=malloc(snap->used);
    copy->inputs=malloc(count*sizeof *copy->inputs);
    copy->extras=malloc(count*sizeof *copy->extras);
    copy->observations=malloc(source->observation_size);
    if(!snap->buf || !copy->inputs || !copy->extras || !copy->observations){
        lab_drop_image(copy);return false;
    }
    for(int r=0;r<snap->nregions;r++){
        SDL_strlcpy(job->names[r],snap->regions[r].name,sizeof job->names[r]);
        snap->regions[r].name=job->names[r];
        job->initial.regions[r].name=job->names[r];
    }
    memcpy(snap->buf,source->checkpoint.data.buf,snap->used);
    memcpy(copy->inputs,source->inputs,count*sizeof *copy->inputs);
    memcpy(copy->extras,source->extras,count*sizeof *copy->extras);
    memcpy(copy->observations,source->observations,source->observation_size);
    copy->observation_size=source->observation_size;
    SDL_strlcpy(copy->key,source->key,sizeof copy->key);
    SDL_strlcpy(job->world,tapes.world,sizeof job->world);
    job->first=lab.first;job->optional=optional;job->order=++lab_write_order;lab_writes_pending++;
    lab_pump_writes(false);
    return true;
}

/* A durable playhead alone cannot help with a rewind before that playhead.
 * Keep at most two earlier points for the same immutable tape, and read their
 * game images only when a seek can actually use them. */
static void lab_configure_prefixes(void)
{
    char value[32];
    int warm=INT32_MIN;
    if(lab_read_line_at(lab.dir,"warm-point.txt",value,sizeof value)){
        char* end;
        long parsed=strtol(value,&end,10);
        if(!*end && parsed>=lab.first && parsed<=lab.last)warm=(int)parsed;
    }
    int requested[2]={warm,tapes.point_count?tapes.points[0]:INT32_MIN};
    if(requested[1]==warm)requested[1]=INT32_MIN;
    for(int i=0;i<2;i++){
        lab_drop_image(&tapes.prefix[i].image);
        tapes.prefix[i].wanted=requested[i];tapes.prefix[i].stored=INT32_MIN;
        tapes.prefix[i].next_write=0;tapes.prefix[i].probed=tapes.prefix[i].rejected=false;
        int n=snprintf(tapes.prefix[i].path,LAB_STATE_PATH,"%s.%s",tapes.cache,i?"fork":"warm");
        if(n<=0 || n>=LAB_STATE_PATH)tapes.prefix[i].path[0]=0;
    }
}

static int lab_probe_prefix(int i)
{
    if(!tapes.prefix[i].probed && *tapes.prefix[i].path){
        tapes.prefix[i].probed=true;
        FILE* f=fopen(tapes.prefix[i].path,"rb");
        if(f){
            LabStateHeader h;
            if(fread(&h,sizeof h,1,f)==1 && !memcmp(h.magic,"MLABST03",8) &&
               !strncmp(h.world,tapes.world,sizeof h.world) &&
               !strncmp(h.key,lab_basename(tapes.prefix[i].path),sizeof h.key) &&
               h.first==lab.first && h.frame>=lab.first && h.frame<=lab.last)
                tapes.prefix[i].stored=h.frame;
            fclose(f);
        }
    }
    return tapes.prefix[i].stored;
}

static LabTapeState* lab_prefix_source(int target,int minimum)
{
    if(!*tapes.cache || target<=minimum)return NULL;
    for(int try_index=0;try_index<2;try_index++){
        int best=-1,latest=minimum;
        for(int i=0;i<2;i++){
            int frame=lab_probe_prefix(i);
            if(!tapes.prefix[i].rejected && frame<=target && frame>latest){best=i;latest=frame;}
        }
        if(best<0)break;
        LabTapeState* image=&tapes.prefix[best].image;
        if(image->checkpoint.valid && image->checkpoint.frame==latest)return image;
        lab_drop_image(image);
        if(lab_read_image(image,tapes.prefix[best].path,lab.first,target))return image;
        tapes.prefix[best].stored=INT32_MIN;tapes.prefix[best].rejected=true;
    }
    return NULL;
}

static LabCheckpoint* lab_persistent_checkpoint(int target,int minimum)
{
    LabTapeState* image=lab_prefix_source(target,minimum);
    return image?&image->checkpoint:NULL;
}

static bool lab_prefix_checkpoint(LabCheckpoint* cp)
{
    return cp==&tapes.prefix[0].image.checkpoint || cp==&tapes.prefix[1].image.checkpoint;
}

static void lab_start_observations(const char* data,uint32_t size);
static bool lab_restore_prefix_log(LabCheckpoint* cp,size_t count)
{
    for(int i=0;i<2;i++){
        LabTapeState* image=&tapes.prefix[i].image;
        if(cp!=&image->checkpoint)continue;
        memcpy(lab.attempt,image->inputs,count*sizeof(LabFrame));
        memcpy(lab.extra,image->extras,count*sizeof(LabExtra));
        if(cp->frame>lab.high_observed){
            lab_start_observations(image->observations,image->observation_size);
            lab.high_observed=cp->frame;
        }
        return true;
    }
    return false;
}

static void lab_save_prefixes(LabTapeState* playhead)
{
    for(int i=0;i<2;i++){
        int frame=tapes.prefix[i].wanted;
        if(frame<lab.first || frame>=playhead->checkpoint.frame || !*tapes.prefix[i].path ||
           SDL_GetTicks()<tapes.prefix[i].next_write || lab_probe_prefix(i)==frame)continue;
        for(int j=0;j<LAB_BRANCH_SLOTS;j++){
            LabCheckpoint* cp=&tapes.branches[j];
            if(!cp->valid || !cp->original || cp->frame!=frame)continue;
            LabTapeState prefix=*playhead;
            prefix.checkpoint=*cp;
            char* row=memchr(prefix.observations,'\n',prefix.observation_size);
            if(!row)break;
            row++;
            const char* end=prefix.observations+prefix.observation_size;
            while(row<end && strtol(row,NULL,10)<=frame){
                char* next=memchr(row,'\n',(size_t)(end-row));
                if(!next)break;
                row=next+1;
            }
            prefix.observation_size=(uint32_t)(row-prefix.observations);
            SDL_strlcpy(prefix.key,tapes.prefix[i].path,sizeof prefix.key);
            lab_submit_write(&prefix,true);
            break;
        }
    }
}

static void lab_save_tape_state(void)
{
    if(!*tapes.cache || !lab_clean_boundary() || lab.frame<lab.first)return;
    LabTapeState* image=lab_image_slot(tapes.cache);
    bool cached=image->checkpoint.valid && !strcmp(image->key,tapes.cache) && image->checkpoint.frame==lab.frame;
    if(!cached && !lab_capture_image(image))return;
#ifdef _WIN32
    /* Cross-process disk snapshots currently depend on the Windows address
     * map. Keep the in-process image on other hosts without copying hundreds
     * of megabytes to a background writer that cannot serialize it. */
    if(image->persisted)lab_state_saved_frame=lab.frame;
    if(SDL_GetTicks()>=image->next_write)lab_submit_write(image,false);
    lab_save_prefixes(image);
#endif
}

static void lab_start_observations(const char* data,uint32_t size)
{
    if(lab.observed)fclose(lab.observed);
    lab.observed=lab_file("observed.csv","wb");
    if(lab.observed){
        if(data && size)fwrite(data,1,size,lab.observed);
        else fputs("frame,port,character,state,x,y,facing,percent,stocks,action_frame,airborne,jumps,shield,hitlag\n",lab.observed);
        fflush(lab.observed);
    }
    lab.high_observed=lab.frame;
}

static void lab_state_startup(void)
{
    if(tapes.initialized)return;
    tapes.initialized=true;
    if(lab.poster_job || !review.interactive ||
       !lab_read_line_at(lab.dir,"state-world.txt",tapes.world,sizeof tapes.world) ||
       !lab_read_line_at(lab.dir,"state-cache.txt",tapes.cache,sizeof tapes.cache))return;
    lab_disk_prepare_writer(&lab.initial.data);
    lab_read_points();lab_configure_prefixes();
    lab_state_arrival_pending=true;
    LabTapeState* image=&tapes.recent[0];
    bool main=lab_read_image(image,tapes.cache,lab.first,lab.target);
    LabTapeState* earlier=lab_prefix_source(lab.target,main?image->checkpoint.frame:lab.first-1);
    if(earlier)image=earlier;
    if((main || earlier) && lab_restore_image(image)){
        lab_start_observations(image->observations,image->observation_size);
        lab_state_origin=earlier?"disk_prefix":"disk";lab_state_restored_frame=lab.frame;
        if(main && !earlier)lab_state_saved_frame=lab.frame;
    }
}

static LabCheckpoint* lab_shared_checkpoint(int before)
{
    LabCheckpoint* best=&lab.initial;
    LabCheckpoint* possible[1+LAB_HISTORY+LAB_PRELOAD_SLOTS+LAB_BRANCH_SLOTS+4+3+1]={&lab.anchor};
    int n=1;
    for(int i=0;i<LAB_HISTORY;i++)possible[n++]=&lab.history[i];
    for(int i=0;i<LAB_PRELOAD_SLOTS;i++)possible[n++]=&lab.preload[i];
    for(int i=0;i<LAB_BRANCH_SLOTS;i++)possible[n++]=&tapes.branches[i];
    for(int i=0;i<4;i++)possible[n++]=&review.adjacent[i];
    for(int i=0;i<3;i++)possible[n++]=&review.trail[i];
    possible[n++]=&review.origin;
    /* Every such checkpoint uses the currently executed input prefix. */
    before=SDL_min(before,lab.first+(int)lab.attempt_length-1);
    for(int i=0;i<n;i++)if(possible[i]->original)lab_consider_checkpoint(&best,possible[i],before);
    return best;
}

/* A checkpoint read from the outgoing tape can also be the new tape's
 * fork. Retain its simulation image in the same bounded family bank so the
 * return trip can reuse this prefix after the outgoing logs are released. */
static void lab_keep_shared_prefixes(int through)
{
    for(int i=0;i<2;i++){
        LabCheckpoint* cp=&tapes.prefix[i].image.checkpoint;
        if(!cp->valid || !cp->original || cp->frame>through)continue;
        LabCheckpoint* keep=NULL;
        bool present=false;
        for(int j=0;j<LAB_BRANCH_SLOTS;j++){
            LabCheckpoint* bank=&tapes.branches[j];
            if(bank->valid && bank->original && bank->frame==cp->frame){present=true;break;}
            if(!bank->valid || bank->frame>through)keep=bank;
            else if(!keep || (keep->valid && keep->frame<=through && bank->frame<keep->frame))keep=bank;
        }
        if(!present && keep){
            LabCheckpoint old=*keep;
            *keep=*cp;*cp=old;
        }
    }
}

static void lab_reset_after_switch(int common,int target,int human)
{
    memset(&named_retry,0,sizeof named_retry);
    lab_reset_input_routes(0,target);
    lab_leave_review();
    frozen_pad.editor_port=-1;
    lab.force_at=INT_MAX;lab.force_suppressed=false;
    review.connected=review.mode=false;
    lab_pad_edit_count=0;
    lab.human=human;lab.controlled=lab.selected_port=lab.takeover_frame=lab.record_port=-1;
    lab.gated=lab.handoff_armed=lab.restore_control=lab.stepping=lab.should_resume=false;
    lab.earliest_change=INT32_MAX;lab.fork_frame=lab.fork_port=-1;lab.input_log_edited=false;
    lab.start=lab.loop_start=lab.target=target;lab.end=lab.last;
    lab.handoff=INT32_MAX-1;lab.opponent=0;lab.speed=100;lab.variation=-1;
    lab.response_at=INT_MAX;lab.response_active=lab.response_paused=lab.mix_tracks=false;lab.generated_inputs=0;
    lab.slot=0;lab.slow_count=lab.step_count=0;
    lab.looping=false;lab.awaiting_host=true;lab.hold_tape=false;lab.pristine=true;
    for(int p=0;p<4;p++)lab.forced_percent[p]=-1;
    for(int i=0;i<LAB_SLOT_COUNT;i++){
        free(lab.slots[i].pads);lab.slots[i]=(LabSlot){0};lab.weight[i]=1;lab_read_slot(i);
    }
    lab.saved.valid=lab.anchor.valid=false;
    for(int i=0;i<LAB_HISTORY;i++)if(lab.history[i].frame>common || !lab.history[i].original)lab.history[i].valid=false;
    for(int i=0;i<LAB_PRELOAD_SLOTS;i++)if(lab.preload[i].frame>common || !lab.preload[i].original)lab.preload[i].valid=false;
    for(int i=0;i<LAB_BRANCH_SLOTS;i++)if(tapes.branches[i].frame>common)tapes.branches[i].valid=false;
    lab.return_to_cue=false;lab.preview_cue=lab.preload_first=lab.loaded_through=INT32_MIN;
    lab.preload_next=0;
    lab.seeking=true;lab.paused=false;lab.error[0]=0;lab.dirty=lab.scene_changed=true;
    lab.attempt_stage_through=lab.stage_through;
}

static void lab_switch_tape(int target,int human)
{
    char dest[LAB_STATE_PATH],world[sizeof tapes.world],cache[sizeof tapes.cache];
    if(lab.poster_job || !*tapes.world || !lab.initial.valid || !lab.ready || lab.parked || lab.recording ||
       human<0 || human>3 || !lab.port_present[human] ||
       !lab_read_line_at(lab.dir,"next-tape.txt",dest,sizeof dest) ||
       !strcmp(dest,lab.dir) ||
       !lab_read_line_at(dest,"state-world.txt",world,sizeof world) || strcmp(world,tapes.world) ||
       !lab_read_line_at(dest,"state-cache.txt",cache,sizeof cache)){
        lab_message("The input recording does not share this match setup");return;
    }
    if(aurora_dvd_inflight() || aurora_arq_inflight()){
        lab_message("Checkpoint unavailable during a stage load; retry the seek");return;
    }

    uint64_t begin=SDL_GetTicks();
    const char* old_dir=lab.dir;
    LabTape old=lab_detach_tape();
    lab.dir=dest;lab_read_timeline();
    int32_t* limits=lab_load("limits.bin",8);
    lab.authority_through=limits?limits[0]:INT32_MAX;
    lab.stage_through=limits?limits[1]:INT32_MAX;
    free(limits);
    LabTape next=lab_detach_tape();
    lab_install_tape(old);lab.dir=old_dir;
    if(!old.pads || !next.pads || next.first!=old.first || target<next.first || target>next.last || lab.error[0]){
        lab_free_tape(next);lab_message("Invalid or incompatible variation tape");return;
    }

    /* First preserve the current replay. A freshly edited draft has its own
     * exported tape, so never bind the parent's cache key to its live state. */
    uint64_t read=SDL_GetTicks();
    lab_save_tape_state();
    uint64_t save=SDL_GetTicks();
    int common=lab_common_frame(&old,&next,SDL_max(lab.frame,target));
    if(lab.earliest_change!=INT32_MAX)common=SDL_min(common,lab.earliest_change-1);
    int last_shared=SDL_min(target,common);
    LabCheckpoint* shared=lab_shared_checkpoint(last_shared);
    bool current=lab.pristine && lab.frame<=last_shared && lab.frame>=shared->frame &&
                 !review.retained && !lab_pad_edit_count;
    int best=current ? lab.frame : shared->frame;
    LabTapeState* hit=lab_image_slot(cache);
    bool memory=hit->checkpoint.valid && !strcmp(hit->key,cache) &&
                hit->checkpoint.frame<=target && hit->checkpoint.frame>=best;
    LabTapeState disk={0};
    bool from_disk=!memory && lab_read_image(&disk,cache,next.first,target) && disk.checkpoint.frame>=best;
    LabTapeState* image=memory?hit:(from_disk?&disk:NULL);
    LabTapeState* borrowed=NULL;
    if(!image || image->checkpoint.frame<last_shared){
        borrowed=lab_prefix_source(last_shared,image?image->checkpoint.frame:best);
        if(borrowed)image=NULL;
    }
    /* The child window and PID are shared. Retire the last Show request
     * before a rollback can replace gameplay under its old acknowledgement. */
    uint64_t choice=SDL_GetTicks();
    aurora_training_set_parked(true,false);
    aurora_training_set_parked(false,false);
    if(image && !lab_restore_image(image))image=NULL;
    if(borrowed && !lab_restore_image(borrowed))borrowed=NULL;
    if(!image && !borrowed && !current){
        review.transition=true;
        bool ok=lab_restore(shared);
        review.transition=false;
        if(!ok){
            lab_drop_image(&disk);lab_free_tape(next);
            lab_message("Checkpoint unavailable during a stage load; retry the seek");return;
        }
    }
    uint64_t restored=SDL_GetTicks();
    uint32_t obs_size=0;
    char* prefix=image || borrowed?NULL:lab_observed_prefix(lab.frame,&obs_size);
    if(from_disk && image){
        lab_drop_image(hit);*hit=disk;memset(&disk,0,sizeof disk);image=hit;
    }
    lab_drop_image(&disk);
    lab_state_origin=image?(memory?"memory":"disk"):(lab.frame>=lab.first?"prefix":"initial");
    lab_state_restored_frame=lab.frame;
    lab_state_saved_frame=image && image->persisted?lab.frame:INT32_MIN;
    lab_state_arrival_pending=true;
    lab_switch_streams();
    SDL_strlcpy(tapes.directory,dest,sizeof tapes.directory);
    SDL_strlcpy(tapes.cache,cache,sizeof tapes.cache);
    lab.dir=tapes.directory;
    lab_install_tape(next);lab_free_tape(old);
    if(lab.fixture_pads)lab_read_physical_fixture();
    lab.command_offset=0;
    LabTapeState* history=image?image:borrowed;
    lab_start_observations(history?history->observations:prefix,history?history->observation_size:obs_size);
    free(prefix);
    lab_keep_shared_prefixes(common);
    lab_read_points();lab_configure_prefixes();
    lab_reset_after_switch(common,target,human);
    if(lab.frame==target)lab_finish_seek();
    lab_switch_ms.read=read-begin;lab_switch_ms.save=save-read;lab_switch_ms.choose=choice-save;
    lab_switch_ms.restore=restored-choice;lab_switch_ms.bind=SDL_GetTicks()-restored;
    lab_status(true);
}
