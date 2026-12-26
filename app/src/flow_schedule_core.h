/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
#ifndef SC_FLOW_SCHEDULE_CORE_H
#define SC_FLOW_SCHEDULE_CORE_H

/* One in-memory, explicitly armed round. Time values are local civil minutes
 * on a consistent calendar, not UTC ticks or elapsed milliseconds. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

enum { J5_SCHEDULE_MAX=64, J5_SCHEDULE_PATH=1024, J5_SCHEDULE_DAY=1440,
       J5_SCHEDULE_GRACE=1, J5_SCHEDULE_DATE_NONE=-1, J5_SCHEDULE_LAST_CIVIL_DAY=3067670 };
typedef enum {
    J5_SCHEDULE_IDLE, J5_SCHEDULE_WAITING, J5_SCHEDULE_RUNNING,
    J5_SCHEDULE_DONE, J5_SCHEDULE_FAILED, J5_SCHEDULE_EXPIRED
} J5ScheduleState;
typedef struct {
    wchar_t path[J5_SCHEDULE_PATH];
    int minute_of_day;
    bool collection;
    int64_t civil_day; /* -1: HH:MM only; else days after local civil 1601-01-01. */
    int64_t due;
    J5ScheduleState state;
    bool queued_during_run;
} J5ScheduleItem;
typedef struct {
    J5ScheduleItem items[J5_SCHEDULE_MAX];
    int count;
    bool armed;
    int running; /* 0 = none; otherwise, 1-based item index */
    bool batch_open;
    int64_t batch_due, observed_now, running_since;
} J5Schedule;

static inline bool
j5_schedule_add_dated(J5Schedule *s,const wchar_t *path,int minute_of_day,bool collection,int64_t civil_day){
    if(s->armed||s->count>=J5_SCHEDULE_MAX||!path||!*path||
       minute_of_day<0||minute_of_day>=J5_SCHEDULE_DAY||
       civil_day<J5_SCHEDULE_DATE_NONE||civil_day>J5_SCHEDULE_LAST_CIVIL_DAY)return false;
    size_t len=wcslen(path);
    if(len>=J5_SCHEDULE_PATH)return false;
    J5ScheduleItem *i=&s->items[s->count];
    memset(i,0,sizeof(*i));
    wmemcpy(i->path,path,len+1);
    i->minute_of_day=minute_of_day;i->collection=collection;i->civil_day=civil_day;
    s->count++;
    return true;
}
static inline bool
j5_schedule_add(J5Schedule *s,const wchar_t *path,int minute_of_day,bool collection){
    return j5_schedule_add_dated(s,path,minute_of_day,collection,J5_SCHEDULE_DATE_NONE);
}
static inline bool
j5_schedule_remove(J5Schedule *s,int index){
    if(s->armed||index<0||index>=s->count)return false;
    s->count--;
    memmove(&s->items[index],&s->items[index+1],(size_t)(s->count-index)*sizeof(s->items[0]));
    memset(&s->items[s->count],0,sizeof(s->items[0]));
    return true;
}
static inline bool
j5_schedule_move(J5Schedule *s,int index,int to){
    if(s->armed||index<0||to<0||index>=s->count||to>=s->count)return false;
    if(index!=to){
        J5ScheduleItem tmp=s->items[index];
        if(index<to) memmove(&s->items[index],&s->items[index+1],(size_t)(to-index)*sizeof(tmp));
        else memmove(&s->items[to+1],&s->items[to],(size_t)(index-to)*sizeof(tmp));
        s->items[to]=tmp;
    }
    return true;
}
static inline bool j5_schedule_valid_time(int64_t civil_now){
    return civil_now>=0&&civil_now<=INT64_MAX-2*J5_SCHEDULE_DAY;
}
static inline bool j5_schedule_terminal(const J5ScheduleItem *i){
    return i->state==J5_SCHEDULE_DONE||i->state==J5_SCHEDULE_FAILED||i->state==J5_SCHEDULE_EXPIRED;
}
static inline int64_t j5_schedule_dated_due(const J5ScheduleItem *i){
    return i->civil_day*J5_SCHEDULE_DAY+i->minute_of_day;
}
static inline bool j5_schedule_eligible_to_arm(const J5ScheduleItem *i,int64_t civil_now){
    if(i->civil_day==J5_SCHEDULE_DATE_NONE)return true;
    if(j5_schedule_terminal(i))return false;
    int64_t due=j5_schedule_dated_due(i);
    return due>=civil_now||(i->civil_day==civil_now/J5_SCHEDULE_DAY&&
                            civil_now-due<=J5_SCHEDULE_GRACE);
}
static inline bool
j5_schedule_arm(J5Schedule *s,int64_t civil_now){
    if(s->armed||!s->count||!j5_schedule_valid_time(civil_now))return false;
    int64_t midnight=civil_now-civil_now%J5_SCHEDULE_DAY;
    bool pending=false;
    for(int n=0;n<s->count;n++){
        J5ScheduleItem *i=&s->items[n];
        if(i->civil_day==J5_SCHEDULE_DATE_NONE){
            i->due=midnight+i->minute_of_day;
            if(i->due<civil_now)i->due+=J5_SCHEDULE_DAY;
        }else{
            if(j5_schedule_terminal(i))continue;
            i->due=j5_schedule_dated_due(i);
            if(!j5_schedule_eligible_to_arm(i,civil_now)){
                i->state=J5_SCHEDULE_EXPIRED;continue;
            }
        }
        i->state=J5_SCHEDULE_WAITING;i->queued_during_run=false;pending=true;
    }
    s->observed_now=civil_now;s->running=0;s->batch_open=false;s->armed=pending;
    return pending;
}
static inline void
j5_schedule_disarm(J5Schedule *s){
    for(int n=0;n<s->count;n++){
        J5ScheduleItem *i=&s->items[n];
        if(i->state==J5_SCHEDULE_RUNNING&&i->civil_day!=J5_SCHEDULE_DATE_NONE)
            i->state=J5_SCHEDULE_FAILED; /* never replay a dated action that started */
        else if(i->state==J5_SCHEDULE_RUNNING||i->state==J5_SCHEDULE_WAITING)
            i->state=J5_SCHEDULE_IDLE;
    }
    s->armed=false;s->running=0;s->batch_open=false;
}
static inline void
j5_schedule_finalize(J5Schedule *s){
    if(s->running)return;
    bool pending=false,batch_pending=false;
    for(int n=0;n<s->count;n++){
        const J5ScheduleItem *i=&s->items[n];
        if(i->state==J5_SCHEDULE_WAITING){
            pending=true;
            if(s->batch_open&&i->due==s->batch_due)batch_pending=true;
        }
    }
    if(!batch_pending)s->batch_open=false;
    if(!pending)s->armed=false;
}
static inline int j5_schedule_running(const J5Schedule *s){
    return s->running?s->running-1:-1;
}
/* A nonnegative return reserves exactly one item until finish or disarm.
 * Poll while busy with available=false; opening the schedule alone does not
 * launch anything. Poll once with available=false before calling finish to
 * register items whose due time elapsed during the last active operation.
 * Never decrease the civil-time high-water mark. */
static inline int
j5_schedule_next(J5Schedule *s,int64_t civil_now,bool available){
    if(!s->armed||!j5_schedule_valid_time(civil_now)||civil_now<s->observed_now)return -1;
    s->observed_now=civil_now;
    for(int n=0;n<s->count;n++){
        J5ScheduleItem *i=&s->items[n];
        if(i->state!=J5_SCHEDULE_WAITING||i->due>civil_now)continue;
        bool same_day=i->due/J5_SCHEDULE_DAY==civil_now/J5_SCHEDULE_DAY;
        if(s->batch_open&&i->due==s->batch_due&&
           (same_day||i->civil_day==J5_SCHEDULE_DATE_NONE))continue;
        if(same_day&&s->running&&i->due>=s->running_since-J5_SCHEDULE_GRACE)i->queued_during_run=true;
        if(!same_day||(!i->queued_during_run&&civil_now-i->due>J5_SCHEDULE_GRACE))
            i->state=J5_SCHEDULE_EXPIRED;
    }
    j5_schedule_finalize(s);
    if(!s->armed||s->running||!available)return -1;
    int best=-1;
    for(int n=0;n<s->count;n++){
        const J5ScheduleItem *i=&s->items[n];
        if(i->state!=J5_SCHEDULE_WAITING||i->due>civil_now||
           (s->batch_open&&i->due!=s->batch_due))continue;
        if(best<0||i->due<s->items[best].due)best=n;
    }
    if(best<0)return -1;
    s->batch_open=true;s->batch_due=s->items[best].due;
    s->items[best].state=J5_SCHEDULE_RUNNING;s->running=best+1;s->running_since=civil_now;
    return best;
}
static inline void
j5_schedule_finish(J5Schedule *s,bool ok){
    if(!s->armed||!s->running)return;
    s->items[s->running-1].state=ok?J5_SCHEDULE_DONE:J5_SCHEDULE_FAILED;
    s->running=0;j5_schedule_finalize(s);
}
#endif
