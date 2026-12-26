/* Frame-indexed controller reports stay outside the game's rollback memory. */
typedef struct { int frame,port; LabPad pad; } LabPadEdit;
static LabPadEdit* lab_pad_edits;
static size_t lab_pad_edit_count,lab_pad_edit_capacity;
typedef struct {
    int32_t frame, socket;
    LabFrame pads, previous;
    LabPad physical;
} LabPadReport;
typedef struct {
    uint32_t sequence;
    LabPadReport report;
    uint32_t end_sequence;
} LabPadPacket;
_Static_assert(sizeof(LabPadPacket)==88,"pad viewer ABI");
static LabPadReport lab_pad_report={.frame=INT32_MIN,.socket=-1};
static FILE* lab_pad_stream;

static void lab_publish_pads(void)
{
    if(!review.interactive || !lab.ready || lab.parked || (lab.poster_job && !lab.promotable) ||
       (lab.seeking && lab.frame<lab.target))return;
    static uint64_t last_poll;
    uint64_t now=SDL_GetTicks();
    if(lab_pad_report.frame==lab.frame && now-last_poll<12)return;
    last_poll=now;
    LabPadReport sample={.frame=lab.frame,.socket=-1,.pads=lab.current};
    if(lab.attempt_length>1)sample.previous=lab.attempt[lab.attempt_length-2];
    if(!lab.poster_job && review.connected){sample.physical=review.pad;sample.socket=review.device;}
    if(!memcmp(&sample,&lab_pad_report,sizeof sample))return;
    lab_pad_report=sample;
    if(!lab_pad_stream)lab_pad_stream=lab_file("pads.bin","w+b");
    if(!lab_pad_stream)return;
    static uint32_t sequence;
    ++sequence;
    if(!sequence)++sequence;
    LabPadPacket packet={sequence,sample,sequence};
    /* Alternate slots. A reader seeing a partial replacement still has the
     * previous complete publication, including its matching sequence tags. */
    if(!fseek(lab_pad_stream,(long)(((sequence-1)%2)*sizeof packet),SEEK_SET)){
        fwrite(&packet,sizeof packet,1,lab_pad_stream);
        fflush(lab_pad_stream);
    }
}

static void lab_write_one_pad(FILE* f,LabPad p)
{
    fprintf(f,"[%u,%d,%d,%d,%d,%u,%u]",p.buttons,p.x,p.y,p.cx,p.cy,p.l,p.r);
}
static void lab_write_pad_status(FILE* f)
{
    lab_publish_pads();
    const LabFrame zero={0};
    const LabFrame* previous=lab.attempt_length>1?&lab.attempt[lab.attempt_length-2]:&zero;
    fprintf(f,"\"edited_frame\":%d,\"edited_port\":%d,",lab_pad_edit_count?lab_pad_edits[0].frame:-1,
            lab_pad_edit_count?lab_pad_edits[0].port:-1);
    fprintf(f,"\"literal_pad\":%s,\"edit_port\":%d,\"frame_edit_target\":",frozen_pad.literal?"true":"false",lab_frozen_port());
    if(lab_edit_rebuilding())fprintf(f,"%d,",lab.target);else fputs("null,",f);
    fputs("\"pads\":[",f);
    for(int port=0;port<4;port++){if(port)fputc(',',f);lab_write_one_pad(f,lab.current.ports[port]);}
    fputs("],\"previous_pads\":[",f);
    for(int port=0;port<4;port++){if(port)fputc(',',f);lab_write_one_pad(f,previous->ports[port]);}
    fprintf(f,"],\"physical_port\":%d,\"physical_pad\":",lab_pad_report.socket);
    if(lab_pad_report.socket>=0)lab_write_one_pad(f,lab_pad_report.physical);else fputs("null",f);
    fputc(',',f);
}

static size_t lab_edit_position(int frame,int port)
{
    size_t lo=0,hi=lab_pad_edit_count;
    while(lo<hi){
        size_t mid=lo+(hi-lo)/2;
        LabPadEdit e=lab_pad_edits[mid];
        if(e.frame<frame || (e.frame==frame && e.port<port))lo=mid+1;else hi=mid;
    }
    return lo;
}
static bool lab_frame_edited(int frame,int port)
{
    size_t at=lab_edit_position(frame,port);
    return at<lab_pad_edit_count && lab_pad_edits[at].frame==frame && lab_pad_edits[at].port==port;
}
static void lab_replace_old_frame_edit(int frame,int port)
{
    if(!lab_pad_edit_count)return;
    size_t at=lab_edit_position(frame,port);
    if(at==lab_pad_edit_count || lab_pad_edits[at].frame!=frame || lab_pad_edits[at].port!=port)return;
    --lab_pad_edit_count;
    memmove(&lab_pad_edits[at],&lab_pad_edits[at+1],(lab_pad_edit_count-at)*sizeof *lab_pad_edits);
}
static void lab_apply_pad_edits(int frame,LabFrame* inputs)
{
    if(!lab_pad_edit_count)return;
    for(size_t i=lab_edit_position(frame,0);i<lab_pad_edit_count && lab_pad_edits[i].frame==frame;i++){
        LabPadEdit* e=&lab_pad_edits[i];
        inputs->ports[e->port]=e->pad;
        lab_changed_at(frame,e->port);
    }
}

/* A second mouse click or USB report can arrive while the previous edit is
 * reconstructing this frame. Only the target of that exact reconstruction
 * remains editable. Its previous input survives in the retained attempt. */
static bool lab_can_edit(int frame)
{
    return lab.ready && !lab.parked && !lab.poster_job && frame>=lab.first &&
        ((lab.paused && !lab.seeking && frame==lab.frame) || (lab_edit_rebuilding() && frame==lab.target));
}
static LabPad lab_effective_edit_pad(int frame,int port)
{
    size_t at=lab_edit_position(frame,port);
    if(at<lab_pad_edit_count && lab_pad_edits[at].frame==frame && lab_pad_edits[at].port==port)
        return lab_pad_edits[at].pad;
    return lab_edit_rebuilding() ? lab.attempt[frame-lab.first].ports[port] : lab.current.ports[port];
}
static bool lab_store_frame_edit(int frame,int port,LabPad pad,bool upcoming)
{
    size_t at=lab_edit_position(frame,port);
    bool replace=at<lab_pad_edit_count && lab_pad_edits[at].frame==frame && lab_pad_edits[at].port==port;
    if(!replace && !lab_grow((void**)&lab_pad_edits,&lab_pad_edit_capacity,lab_pad_edit_count+1,sizeof *lab_pad_edits)){
        lab_message("Cannot allocate another edited input");return false;
    }
    if(upcoming || !lab_edit_rebuilding()){
        if(!upcoming){
            if(!lab_begin_frame_edit(frame))return false;
            frozen_pad.rebuilding_frame=frame;
        }
        lab_invalidate_frame_history(frame);
    }
    lab.drawn_frame=INT32_MIN;lab.error[0]=0;lab.dirty=true;
    if(!replace){
        memmove(lab_pad_edits+at+1,lab_pad_edits+at,(lab_pad_edit_count-at)*sizeof *lab_pad_edits);
        lab_pad_edit_count++;
    }
    lab_pad_edits[at]=(LabPadEdit){frame,port,pad};
    /* A paused slot already contains this tick. The resimulation below
     * deliberately does not append a second sample to that recording. */
    if(lab.recording && port==lab.record_port && frame>=lab.record_origin){
        size_t index=(size_t)(frame-lab.record_origin);
        LabSlot* slot=&lab.slots[lab.slot];
        if(index<slot->length)slot->pads[index]=pad;
    }
    return true;
}

static void lab_edit_command(const char* line,bool patch)
{
    int frame,port,buttons,x,y,cx,cy,l,r,button_mask=0x1f7f,axis_mask=63;
    char trailing;
    lab.error[0]=0;lab.dirty=true;
    int count=patch ? sscanf(line,"%*d %*s %d %d %d %d %d %d %d %d %d %d %d %c",
                            &frame,&port,&button_mask,&buttons,&axis_mask,&x,&y,&cx,&cy,&l,&r,&trailing)
                    : sscanf(line,"%*d %*s %d %d %d %d %d %d %d %d %d %c",
                            &frame,&port,&buttons,&x,&y,&cx,&cy,&l,&r,&trailing);
    if(count!=(patch ? 11 : 9) || port<0 || port>3 || !lab.port_present[port] ||
       (button_mask & ~0x1f7f) || (buttons & ~0x1f7f) || (axis_mask & ~63) ||
       x< -128 || x>127 || y< -128 || y>127 || cx< -128 || cx>127 || cy< -128 || cy>127 ||
       l<0 || l>255 || r<0 || r>255){
        lab_message("Invalid GameCube input or fighter port");return;
    }
    if(!lab_can_edit(frame)){lab_message("Pause on the frame to edit its input");return;}
    LabPad original=lab_effective_edit_pad(frame,port),pad=original;
    pad.buttons=(pad.buttons & ~button_mask) | (buttons & button_mask);
    if(axis_mask & 1)pad.x=(int8_t)x;
    if(axis_mask & 2)pad.y=(int8_t)y;
    if(axis_mask & 4)pad.cx=(int8_t)cx;
    if(axis_mask & 8)pad.cy=(int8_t)cy;
    if(axis_mask & 16)pad.l=(uint8_t)l;
    if(axis_mask & 32)pad.r=(uint8_t)r;
    if(memcmp(&original,&pad,sizeof pad))lab_store_frame_edit(frame,port,pad,false);
}
/* Reject resting adapter noise independently on each component. Compare with
 * its last accepted value so a slow deliberate motion accumulates. Releasing
 * a displaced axis writes zero even if the recorded axis had been held. */
static int lab_quiet_axis(int raw)
{
    return abs(raw)<=5 ? 0 : raw;
}
static bool lab_axis_moved(int raw,int previous)
{
    if(raw==previous)return false;
    if(!previous)return abs(raw)>=8;
    return !raw || abs(raw-previous)>=2;
}
static void lab_sample_frame_controls(LabPad previous,LabPad pad,bool eligible,uint16_t literal_taps)
{
    if(lab.fixture_pads && !review.live_fixture)return;
    int port=lab_frozen_port();
    int frame=lab_edit_rebuilding() ? lab.target : lab.frame;
    LabPad* baseline=&frozen_pad.analog_baseline;
    pad.x=lab_quiet_axis(pad.x);pad.y=lab_quiet_axis(pad.y);
    pad.cx=lab_quiet_axis(pad.cx);pad.cy=lab_quiet_axis(pad.cy);
    pad.l=lab_quiet_axis(pad.l);pad.r=lab_quiet_axis(pad.r);
    if(!eligible || port!=frozen_pad.last_port || port<0 || !lab_can_edit(frame)){
        *baseline=pad;frozen_pad.last_port=port;return;
    }
    uint16_t changed=(previous.buttons ^ pad.buttons) & (0x1f7f & ~LAB_TRANSPORT_BUTTONS);
    bool x=lab_axis_moved(pad.x,baseline->x),y=lab_axis_moved(pad.y,baseline->y);
    bool cx=lab_axis_moved(pad.cx,baseline->cx),cy=lab_axis_moved(pad.cy,baseline->cy);
    bool l=lab_axis_moved(pad.l,baseline->l),r=lab_axis_moved(pad.r,baseline->r);
    bool armed=lab.gated && !lab.recording && port==lab.selected_port && lab.controlled<0;
    /* Keep the same latch while moving and frozen. A button held through
     * the lock is not a new press, even on a one-frame step. Check every
     * report for a deadzone crossing before filtering small editor deltas. */
    bool gameplay=armed ? lab_first_input(pad,review.connected,review.device,frame) &&
                          (lab_input_mask(pad,0) & ~lab_input_mask(previous,0))
                        : changed || x || y || cx || cy || l || r;
    if(!gameplay && !literal_taps)return;
    *baseline=pad;
    /* Literal transport taps are single-frame edits. A gameplay press,
     * including one while paused, supplies the entire physical report. */
    LabPad edited=lab_effective_edit_pad(frame,port);
    if(gameplay){
        pad.buttons &= 0x1f7f & ~LAB_TRANSPORT_BUTTONS;
        if(frozen_pad.literal)pad.buttons|=edited.buttons & LAB_TRANSPORT_BUTTONS;
        edited=pad;
    }
    edited.buttons^=literal_taps;
    if(lab_store_frame_edit(frame,port,edited,false) && gameplay && armed)
        lab_take_control(frame);
}

/* The editor can follow the other fighter while the desktop keeps its
 * normal takeover selection. A held pad plus frame advance belongs to that
 * editor, including when there is no gameplay edge on the new frame. */
static void lab_carry_editor_input(int frame,int port,LabPad held)
{
    held.buttons &= 0x1f7f & ~LAB_TRANSPORT_BUTTONS;
    if(!held.buttons && abs(held.x)<8 && abs(held.y)<8 && abs(held.cx)<8 &&
       abs(held.cy)<8 && held.l<8 && held.r<8)return;
    lab_store_frame_edit(frame,port,held,true);
}

static void lab_discard_inputs_from(int frame,int port)
{
    if(!lab.ready || lab.parked || lab.poster_job || lab.seeking || !lab.paused){
        lab_message("Pause before clearing recorded inputs");return;
    }
    int last=lab_recorded_through();
    if(lab.timeline && lab.last>last)last=lab.last;
    if(lab_pad_edit_count && lab_pad_edits[lab_pad_edit_count-1].frame>last)
        last=lab_pad_edits[lab_pad_edit_count-1].frame;
    if(frame<lab.first || frame>last || port< -1 || port>3 || (port>=0 && !lab.port_present[port])){
        lab_message("Choose a recorded frame and an occupied fighter");return;
    }
    /* Restore before the cut. The simulation can replay the retained prefix
     * from this checkpoint, then consumes the loaded source on the cut tick. */
    if(!lab_rewind_frame(frame,frame-1))return;
    lab_reset_input_routes(0,frame);
    if(lab.recording){
        lab_stop_recording();
        lab.paused=false; /* rewind always targets at least one later tick */
    }
    lab_invalidate_frame_history(frame);
    lab_pad_edit_count=lab_edit_position(frame,0);
    if(review.through>=frame)review.through=frame-1;
    if(review.fork_port>=0 && review.fork>=frame)review.fork=review.fork_port=-1;
    if(lab.earliest_change>=frame)lab.earliest_change=INT32_MAX;
    review.overdub=false;
    review.held_direction=0;review.read=review.write;
    lab.controlled=lab.takeover_frame=lab.record_port=-1;
    lab.handoff_armed=lab.restore_control=false;lab.handoff=INT32_MAX-1;
    lab.selected_port=port;lab.gated=port>=0;
    if(lab.gated){
        lab.human=port;lab.earliest_input=frame+1;
        lab_reset_gate();
    }
}

static bool lab_write_tail_pad(FILE* f,int32_t frame,int32_t port,LabPad pad,LabProcessed processed)
{
    return fwrite(&frame,4,1,f)==1 && fwrite(&port,4,1,f)==1 &&
           fwrite(&pad,sizeof pad,1,f)==1 && fwrite(&processed,sizeof processed,1,f)==1;
}
/* Preserve an edited/recorded future when the user saves with the cursor back
 * in the past. Python overlays these rows on a fresh authored timeline. */
static bool lab_export_future_inputs(void)
{
    int end=lab_recorded_through();
    if(end<lab.frame)end=lab.frame;
    if(lab_pad_edit_count && lab_pad_edits[lab_pad_edit_count-1].frame>end)
        end=lab_pad_edits[lab_pad_edit_count-1].frame;
    FILE* f=lab_file("attempt-future.tmp","wb");
    if(!f)return false;
    int32_t end32=end;
    bool ok=fwrite("MLABFUT1",1,8,f)==8 && fwrite(&end32,4,1,f)==1;
    int through=lab_recorded_through();
    for(int frame=lab.frame+1;ok && frame<=through;frame++){
        size_t offset=(size_t)(frame-lab.first);
        if(offset>=lab.attempt_capacity || offset>=lab.extra_capacity){ok=false;break;}
        for(int port=0;ok && port<4;port++){
            if(!lab.port_present[port] || lab_frame_edited(frame,port))continue;
            ok=lab_write_tail_pad(f,frame,port,lab.attempt[offset].ports[port],lab.extra[offset].inputs[port]);
        }
    }
    LabProcessed hardware={.x=NAN};
    for(size_t i=lab_edit_position(lab.frame+1,0);ok && i<lab_pad_edit_count;i++){
        LabPadEdit* edit=&lab_pad_edits[i];
        ok=lab_write_tail_pad(f,edit->frame,edit->port,edit->pad,hardware);
    }
    if(fclose(f)!=0)ok=false;
    return ok && lab_replace("attempt-future.tmp","attempt-future.bin");
}
