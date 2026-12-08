/* Civil GameCube-epoch calendar. No timezone or host ABI enters the wire. */
#ifndef PC_STAGE_CALENDAR_H
#define PC_STAGE_CALENDAR_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { unsigned year,month,day,hour,minute,second; } PcStageDate;
static inline bool pc_stage_leap(unsigned y) { return y%4==0 && (y%100!=0 || y%400==0); }
static inline unsigned pc_stage_month_days(unsigned y,unsigned m) {
    static const unsigned n[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    return m>=1 && m<=12 ? n[m-1]+(m==2&&pc_stage_leap(y)):0;
}
static inline bool pc_stage_date_encode(PcStageDate d,uint32_t* result) {
    uint64_t days=0,seconds;unsigned y,m;
    if(!result || d.year<2000 || d.year>2136 || !d.month || d.month>12 ||
       !d.day || d.day>pc_stage_month_days(d.year,d.month) || d.hour>23 ||
       d.minute>59 || d.second>59) return false;
    for(y=2000;y<d.year;y++) days+=365+pc_stage_leap(y);
    for(m=1;m<d.month;m++) days+=pc_stage_month_days(d.year,m);
    days+=d.day-1;seconds=days*86400+d.hour*3600+d.minute*60+d.second;
    if(seconds>UINT32_MAX)return false;*result=(uint32_t)seconds;return true;
}
static inline PcStageDate pc_stage_date_decode(uint32_t value) {
    PcStageDate d={2000,1,1,0,0,0};unsigned days=value/86400,n;
    value%=86400;d.hour=value/3600;value%=3600;d.minute=value/60;d.second=value%60;
    while(days>=(n=365+pc_stage_leap(d.year))) {days-=n;d.year++;}
    while(days>=(n=pc_stage_month_days(d.year,d.month))) {days-=n;d.month++;}
    d.day=days+1;return d;
}
static inline uint32_t pc_stage_date_advance(uint32_t base,int64_t frames) {
    uint64_t seconds=(uint64_t)base+(frames>0?(uint64_t)frames/60:0);
    return seconds>UINT32_MAX?UINT32_MAX:(uint32_t)seconds;
}
#endif
