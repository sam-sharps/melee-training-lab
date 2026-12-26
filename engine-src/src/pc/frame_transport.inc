/* One native transport for the live controller and the desktop. Memory held by
 * the host survives rollback. The input log is the active attempt's raw input,
 * including its unplayed future when the user inspects an earlier frame. */

static int lab_recorded_through(void)
{
    return review.retained && review.through>lab.frame ? review.through : lab.frame;
}
static bool lab_logged_tick(void)
{
    return review.retained && lab.frame+1<=review.through && (!lab.seeking || review.transition);
}
static void lab_invalidate_frame_history(int frame)
{
    for(size_t i=0;i<sizeof review.adjacent/sizeof *review.adjacent;i++)
        if(review.adjacent[i].frame>=frame)review.adjacent[i].valid=false;
    if(review.origin.frame>=frame)review.origin.valid=false;
    for(size_t i=0;i<sizeof review.trail/sizeof *review.trail;i++)
        if(review.trail[i].frame>=frame)review.trail[i].valid=false;
    if(review.retained && review.authority>=frame)review.authority=frame-1;
    /* A source preload must not restore on the far side of a manual edit. */
    for(int i=0;i<LAB_PRELOAD_SLOTS;i++)
        if(lab.preload[i].frame>=frame)lab.preload[i].valid=false;
    for(int i=0;i<LAB_HISTORY;i++)
        if(lab.history[i].frame>=frame)lab.history[i].valid=false;
    if(lab.anchor.frame>=frame)lab.anchor.valid=false;
    if(lab.saved.frame>=frame)lab.saved.valid=false;
}
static void lab_leave_review(void)
{
    frozen_pad.rebuilding_frame=INT32_MIN;
    frozen_pad.last_port=-1;frozen_pad.down_pending=frozen_pad.literal=false;
    review.overdub=review.retained=review.transition=false;
    review.held_direction=0;review.repeating=false;
    review.read=review.write=0;
    for(size_t i=0;i<sizeof review.adjacent/sizeof *review.adjacent;i++)review.adjacent[i].valid=false;
    review.origin.valid=false;
    for(size_t i=0;i<sizeof review.trail/sizeof *review.trail;i++)review.trail[i].valid=false;
}
static void lab_step_snapshot(void)
{
    if(!lab.ready || lab.parked || lab.frame<lab.first || aurora_dvd_inflight() || aurora_arq_inflight())return;
    const int n=(int)(sizeof review.adjacent/sizeof *review.adjacent);
    for(int i=0;i<n;i++)if(review.adjacent[i].valid && review.adjacent[i].frame==lab.frame)return;
    LabCheckpoint* next=&review.adjacent[review.slot];
    /* A long held scan otherwise evicts every local rollback anchor. Keep
     * its first frame and a sparse trail, recycling the existing buffers
     * by moving checkpoint ownership rather than copying snapshots twice. */
    LabCheckpoint* keep=NULL;
    bool practice_history=next->valid && review.mode && !lab.poster_job;
    if(practice_history && !review.origin.valid)keep=&review.origin;
    else if(practice_history && (next->frame-lab.first)%48==0){
        keep=&review.trail[review.trail_slot];
        review.trail_slot=(review.trail_slot+1)%(sizeof review.trail/sizeof *review.trail);
    }
    if(keep){LabCheckpoint old=*keep;*keep=*next;*next=old;}
    lab_take(next);
    if(next->valid)review.slot=(review.slot+1)%n;
}
static void lab_consider_checkpoint(LabCheckpoint** best,LabCheckpoint* candidate,int before)
{
    if(candidate->valid && candidate->frame<=before && (!*best || candidate->frame>(*best)->frame) &&
       !snapshot_unusable(&candidate->data))*best=candidate;
}
static bool lab_rewind_frame(int target,int before)
{
    /* A retained/source checkpoint beyond a newly changed input route has
     * not seen that change. Simulate forward from the last recorded tick. */
    for(int p=0;p<4;p++)
        if((replay_input.changed & (1u<<p)) && before>replay_input.written[p])
            before=replay_input.written[p];
    int fork=review.retained ? review.fork : lab.fork_frame;
    bool forked=review.retained ? review.fork_port>=0 : lab.fork_port>=0;
    if(lab.fork_port>=0 && (!forked || lab.fork_frame<fork)){fork=lab.fork_frame;forked=true;}
    /* Original snapshot slots may contain the source's unmodified future.
     * The adjacent snapshots, in contrast, always belong to this attempt. */
    int original_before=before;
    if(forked && fork<=original_before)original_before=fork-1;
    LabCheckpoint* cp=lab_source(original_before,true);
    while(cp && snapshot_unusable(&cp->data))cp=lab_source(cp->frame-1,true);
    lab_consider_checkpoint(&cp,&review.origin,before);
    for(size_t i=0;i<sizeof review.trail/sizeof *review.trail;i++)
        lab_consider_checkpoint(&cp,&review.trail[i],before);
    for(size_t i=0;i<sizeof review.adjacent/sizeof *review.adjacent;i++){
        lab_consider_checkpoint(&cp,&review.adjacent[i],before);
    }
    if(!cp){lab_message("No checkpoint is available before this frame");return false;}
    int from=lab.frame, fork_port=lab.fork_port;
    if(!review.retained || from>review.through){
        review.through=review.authority=from;
        review.fork=lab.fork_frame;review.fork_port=fork_port;
    }
    frozen_pad.rebuilding_frame=INT32_MIN;
    review.transition=true;  /* preserve the branch log in lab_restore */
    if(!lab_restore(cp)){
        review.transition=false;
        pc_log_line("lab: could not restore frame %d for %d (current %d, disk %d, ARQ %d)",
                    cp->frame,target,from,(int)aurora_dvd_inflight(),(int)aurora_arq_inflight());
        lab_message("Checkpoint unavailable during a stage load; retry the seek");return false;
    }
    review.retained=true;review.overdub=false;
    lab.stepping=false;lab.should_resume=lab.restore_control=false;
    lab.target=target;lab.seeking=lab.frame<target;lab.paused=!lab.seeking;
    review.transition=lab.seeking;
    review.mode=true;lab.dirty=true;
    /* Ownership belongs to the requested cursor, not the older checkpoint
     * used to reach it. Replaying a past input must not replay its hotkeys
     * or silently put the controller back in charge on the next tick. */
    if(lab.gated && lab.controlled>=0 && target<lab.takeover_frame){
        lab.takeover_frame=-1;lab.controlled=-1;
        lab_reset_gate();
    }
    if(!lab.seeking && !lab.poster_job)lab_inspect_live();
    return true;
}
static bool lab_begin_frame_edit(int frame)
{
    if(!lab.ready || lab.parked || lab.seeking || !lab.paused || frame!=lab.frame || frame<lab.first){
        lab_message("Pause on the frame to edit its inputs");return false;
    }
    review.held_direction=0;
    return lab_rewind_frame(frame,frame-1);
}
static void lab_queue_step(int direction)
{
    if(!lab.ready || lab.parked)return;
    review.held_direction=0;
    lab.error[0]=0;
    if(direction<0 && lab.recording)lab_stop_recording();
    unsigned next=(review.write+1)%sizeof review.directions;
    if(next==review.read){lab_message("Frame controls are busy");return;}
    review.directions[review.write]=(int8_t)direction;review.write=next;
    review.mode=true;lab.dirty=true;
}
static void lab_apply_step(int repeat)
{
    bool queued=review.read!=review.write;
    if((!queued && !repeat) || lab.seeking || lab.stepping)return;
    int direction=queued ? review.directions[review.read] : repeat;
    review.repeating=!queued;
    /* A tap retains each neighboring frame. A held scan already captures a
     * checkpoint every 12th frame. Input and fighter history remain exact on
     * every tick, including the frames between these checkpoints. */
    if(queued)lab_step_snapshot();
    if(direction<0 && lab.frame>lab.first){
        if(aurora_dvd_inflight() || aurora_arq_inflight())return;
        if(!lab_rewind_frame(lab.frame-1,lab.frame-1)){
            /* Disk I/O was checked above. A rejected checkpoint cannot be
             * repaired by repeatedly running the same queued command. Stop
             * here and still allow the next physical direction to act. */
            review.held_direction=0;
            lab.paused=true;lab.should_resume=false;
        }
    }else if(direction>0 && (lab.frame<lab.last || lab.controlled>=0 || lab.recording || replay_input.muted ||
                           (review.retained && lab.frame<review.through))){
        lab.paused=false;lab.stepping=true;lab.should_resume=false;
    }else{
        lab.paused=true;lab.should_resume=false;
    }
    if(queued)review.read=(review.read+1)%sizeof review.directions;
}
static void lab_set_frame_mode(bool pause)
{
    if(lab.parked)return;
    review.held_direction=0;
    review.read=review.write;
    if(!pause)frozen_pad.literal=frozen_pad.down_pending=false;
    review.mode=pause;lab.stepping=false;
    lab.should_resume=!pause;lab.paused=pause && !lab.seeking;
    lab.dirty=true;
}
static bool lab_edit_rebuilding(void)
{
    return lab.seeking && review.transition && frozen_pad.rebuilding_frame==lab.target && lab.frame<lab.target;
}
static int lab_frozen_port(void)
{
    if(frozen_pad.editor_port>=0)return frozen_pad.editor_port;
    if(lab.recording)return lab.record_port;
    return lab.gated ? lab.selected_port : lab.controlled;
}
static void lab_sample_frame_controls(LabPad previous,LabPad pad,bool eligible,uint16_t literal_taps);
static int lab_hotkeys(void)
{
    if(!review.interactive || lab.poster_job || (lab.seeking && !review.transition) || lab.parked)return 0;
    LabPad pad;int device;
    bool connected=lab_physical(lab.frame+1,&pad,&device);
    uint16_t held=pad.buttons & LAB_TRANSPORT_BUTTONS;
    bool same_device=connected && review.connected && device==review.device;
    uint16_t edges=same_device ? held & ~review.held : 0;
    uint16_t horizontal=held & (PAD_BUTTON_LEFT|PAD_BUTTON_RIGHT);
    uint16_t previous=review.held & (PAD_BUTTON_LEFT|PAD_BUTTON_RIGHT);
    int previous_direction=review.held_direction;
    LabPad old=review.pad;
    review.connected=connected;review.device=device;review.held=held;review.pad=pad;
    bool frozen=(lab.paused && !lab.seeking) || lab_edit_rebuilding();
    uint64_t now=SDL_GetTicksNS();
    /* Down retries immediately in motion. While frozen, wait for its release
     * to distinguish a tap from holding it to edit the transport buttons. */
    bool retry=(edges & PAD_BUTTON_DOWN) && !frozen;
    uint16_t literal_taps=0;
    if(!same_device || !frozen)frozen_pad.down_pending=false;
    if(!frozen)frozen_pad.literal=false;
    if((edges & PAD_BUTTON_DOWN) && frozen){
        frozen_pad.down_pending=true;frozen_pad.down_since=now;
    }
    if(frozen_pad.down_pending){
        if((held & PAD_BUTTON_DOWN) && now-frozen_pad.down_since>=600000000){
            frozen_pad.literal=!frozen_pad.literal;frozen_pad.down_pending=false;
            review.held_direction=0;lab.dirty=true;
        }else if(!(held & PAD_BUTTON_DOWN)){
            frozen_pad.down_pending=false;
            if(frozen_pad.literal)literal_taps=PAD_BUTTON_DOWN;
            else retry=true;
        }
    }
    if(frozen_pad.literal)
        literal_taps|=edges & (LAB_TRANSPORT_BUTTONS & ~PAD_BUTTON_DOWN);
    /* A transport tap plus Up arrives on the destination step. Between
     * repeats the visible frame is still editable, even with Right held. */
    bool repeat_due=review.held_direction && horizontal && now>=review.repeat_ns;
    bool editing=connected && same_device && frozen && !lab.poster_job &&
        (frozen_pad.literal || (!edges && !retry && !repeat_due && review.read==review.write));
    lab_sample_frame_controls(old,pad,editing,literal_taps);
    if(editing && horizontal && lab_edit_rebuilding())review.held_direction=previous_direction;
    if(frozen_pad.literal)return 0;
    int direction=0;
    if(horizontal==PAD_BUTTON_RIGHT)direction=1;
    else if(horizontal==PAD_BUTTON_LEFT)direction=-1;
    else if(horizontal){
        /* Some devices briefly report both contacts during a reversal. */
        uint16_t fresh=edges & horizontal;
        direction=fresh==PAD_BUTTON_RIGHT ? 1 : fresh==PAD_BUTTON_LEFT ? -1 : previous_direction;
    }
    if(review.held_direction && (!same_device || !review.mode || review.held_direction!=direction)){
        review.held_direction=0;
        lab.dirty=true;  /* publish the final settled cursor on release */
    }
    /* Start mirrors Pause / Resume, including a plain paused preview promoted
     * into practice. Up belongs to the fighter on both playback paths. */
    if(edges & PAD_BUTTON_START)lab_set_frame_mode(!lab.paused);
    else if(retry){
        bool pause=review.mode;
        lab_stop_recording();lab_pick_variation();
        lab_seek(lab.start,!pause,LAB_RETRY);
        if(lab.seeking && lab.frame==lab.target)lab_finish_seek();
        review.mode=pause;
    }else if(direction && ((edges & horizontal) || (same_device && previous==(PAD_BUTTON_LEFT|PAD_BUTTON_RIGHT)
                                                      && previous_direction!=direction))){
        lab_queue_step(direction);
        review.held_direction=direction;
        review.press_ns=SDL_GetTicksNS();
        review.repeat_ns=review.press_ns+320000000;
    }else if(review.held_direction && !lab.seeking && !lab.stepping && review.read==review.write){
        uint64_t now=SDL_GetTicksNS();
        if(now>=review.repeat_ns){
            uint64_t ramp=SDL_min(now-review.press_ns-320000000,980000000);
            double hz=12.0+48.0*(double)ramp/980000000.0;
            /* Schedule from now, never accumulate overdue input requests.
             * A slow restore may finish just as the user lets go. The next
             * sample must still be held before another step is issued. */
            review.repeat_ns=now+(uint64_t)(1000000000.0/hz);
            return direction;
        }
    }
    return 0;
}
