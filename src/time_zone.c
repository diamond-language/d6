/* Named IANA time zones (`make TZ=1`): a reader for the system's TZif files
 * (RFC 8536) plus the POSIX TZ rule in their footer, which covers instants
 * after the last listed transition. See time_zone.h and docs/time.md. */
/* O_CLOEXEC and the other POSIX.1-2008 names. */
#define _POSIX_C_SOURCE 200809L

#include "time_zone.h"

#ifndef DIAMOND_TZ

bool diamond_time_zones_compiled(void) { return false; }

DiamondZoneLoadStatus diamond_time_zone_load(const char *name,size_t length,
        const DiamondTimeZone **out_zone) {
    (void)name;(void)length;*out_zone=nullptr;
    return DIAMOND_ZONE_UNAVAILABLE;
}

const char *diamond_time_zone_name(const DiamondTimeZone *zone) { (void)zone;return ""; }

DiamondZoneInfo diamond_time_zone_at(const DiamondTimeZone *zone,int64_t epoch) {
    (void)zone;(void)epoch;
    return (DiamondZoneInfo){.offset=0,.dst=false,.abbreviation="UTC"};
}

int64_t diamond_time_zone_from_wall(const DiamondTimeZone *zone,int64_t wall) {
    (void)zone;return wall;
}

#else

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { ZONE_NAME_MAX=255,ZONE_FILE_MAX=1<<19,ZONE_ABBREVIATION_MAX=16 };

typedef struct ZoneType {
    int32_t offset;
    bool dst;
    uint16_t abbreviation;  /* index into the zone's abbreviation bytes */
} ZoneType;

/* One end of a daylight-saving period: Jn (1..365, no Feb 29), n (0..365)
 * or Mm.w.d (day d of week w of month m), at `time` seconds of wall clock. */
typedef struct RuleDate {
    char kind;
    int month,week,day;
    int32_t time;
} RuleDate;

typedef struct ZoneRule {
    char standard_name[ZONE_ABBREVIATION_MAX];
    char daylight_name[ZONE_ABBREVIATION_MAX];
    int32_t standard_offset,daylight_offset;  /* east of UTC */
    bool has_daylight;
    RuleDate start,end;
} ZoneRule;

struct DiamondTimeZone {
    char name[ZONE_NAME_MAX+1];
    size_t transition_count;
    int64_t *transitions;
    uint8_t *transition_types;
    size_t type_count;
    ZoneType *types;
    char *abbreviations;  /* NUL-terminated strings, plus one extra NUL */
    size_t abbreviation_length;
    bool has_rule;
    ZoneRule rule;
    DiamondTimeZone *next;
};

static pthread_mutex_t zone_cache_lock=PTHREAD_MUTEX_INITIALIZER;
static DiamondTimeZone *zone_cache;

bool diamond_time_zones_compiled(void) { return true; }

const char *diamond_time_zone_name(const DiamondTimeZone *zone) { return zone->name; }

/* Names are relative paths of letters, digits and . _ + -, with no empty,
 * "." or ".." component. right/ zones count leap seconds, which Time does not. */
static bool zone_name_valid(const char *name,size_t length) {
    if(length==0||length>ZONE_NAME_MAX)return false;
    if(length>=6&&memcmp(name,"right/",6)==0)return false;
    size_t component=0;
    for(size_t index=0;index<=length;index++) {
        if(index==length||name[index]=='/') {
            const size_t size=index-component;
            if(size==0)return false;
            if(name[component]=='.'&&(size==1||(size==2&&name[component+1]=='.')))return false;
            component=index+1;
            continue;
        }
        const char c=name[index];
        const bool allowed=(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||
            c=='_'||c=='-'||c=='+'||c=='.';
        if(!allowed)return false;
    }
    return true;
}

static char *read_zone_file(const char *name,size_t length,size_t *out_size) {
    const char *directory=getenv("TZDIR");
    if(directory==nullptr||directory[0]!='/')directory="/usr/share/zoneinfo";
    const size_t directory_length=strlen(directory);
    char *path=malloc(directory_length+length+2);
    if(path==nullptr)return nullptr;
    memcpy(path,directory,directory_length);
    path[directory_length]='/';
    memcpy(path+directory_length+1,name,length);
    path[directory_length+1+length]='\0';
    const int fd=open(path,O_RDONLY|O_CLOEXEC);
    free(path);
    if(fd<0)return nullptr;
    struct stat info;
    if(fstat(fd,&info)!=0||!S_ISREG(info.st_mode)||info.st_size<44||info.st_size>ZONE_FILE_MAX) {
        close(fd);return nullptr;
    }
    const size_t size=(size_t)info.st_size;
    char *bytes=malloc(size);
    if(bytes==nullptr) { close(fd);return nullptr; }
    size_t done=0;
    while(done<size) {
        const ssize_t got=read(fd,bytes+done,size-done);
        if(got<0&&errno==EINTR)continue;
        if(got<=0)break;
        done+=(size_t)got;
    }
    close(fd);
    if(done!=size) { free(bytes);return nullptr; }
    *out_size=size;
    return bytes;
}

static uint32_t read_u32(const unsigned char *at) {
    return (uint32_t)at[0]<<24|(uint32_t)at[1]<<16|(uint32_t)at[2]<<8|(uint32_t)at[3];
}

static int64_t read_i64(const unsigned char *at) {
    const uint64_t high=read_u32(at),low=read_u32(at+4);
    return (int64_t)(high<<32|low);
}

typedef struct TzifCounts {
    uint32_t utc_indicators,standard_indicators,leaps,transitions,types,characters;
} TzifCounts;

static bool read_counts(const unsigned char *at,size_t available,TzifCounts *counts) {
    if(available<44||memcmp(at,"TZif",4)!=0)return false;
    counts->utc_indicators=read_u32(at+20);
    counts->standard_indicators=read_u32(at+24);
    counts->leaps=read_u32(at+28);
    counts->transitions=read_u32(at+32);
    counts->types=read_u32(at+36);
    counts->characters=read_u32(at+40);
    return counts->types>=1&&counts->types<=256&&counts->characters>=1&&
        counts->characters<=4096&&counts->transitions<=65536&&counts->leaps<=4096&&
        (counts->utc_indicators==0||counts->utc_indicators==counts->types)&&
        (counts->standard_indicators==0||counts->standard_indicators==counts->types);
}

static size_t data_size(const TzifCounts *counts,size_t time_size) {
    return (size_t)counts->transitions*time_size+counts->transitions+
        (size_t)counts->types*6+counts->characters+
        (size_t)counts->leaps*(time_size+4)+counts->standard_indicators+counts->utc_indicators;
}

/* --- POSIX TZ rule strings ------------------------------------------- */

static bool parse_rule_name(const char **cursor,char *out) {
    const char *at=*cursor;
    size_t length=0;
    if(*at=='<') {
        at++;
        while(*at!='\0'&&*at!='>') {
            const char c=*at;
            if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='+'||c=='-'))return false;
            if(length+1>=ZONE_ABBREVIATION_MAX)return false;
            out[length++]=c;at++;
        }
        if(*at!='>'||length<3)return false;
        at++;
    } else {
        while((*at>='A'&&*at<='Z')||(*at>='a'&&*at<='z')) {
            if(length+1>=ZONE_ABBREVIATION_MAX)return false;
            out[length++]=*at++;
        }
        if(length<3)return false;
    }
    out[length]='\0';
    *cursor=at;
    return true;
}

static bool parse_rule_number(const char **cursor,int most,int *out) {
    const char *at=*cursor;
    if(*at<'0'||*at>'9')return false;
    int value=0;
    while(*at>='0'&&*at<='9') {
        value=value*10+(*at-'0');
        if(value>most)return false;
        at++;
    }
    *out=value;*cursor=at;
    return true;
}

/* [+-]hh[:mm[:ss]], hours up to 167 (RFC 8536's extension for rule times). */
static bool parse_rule_time(const char **cursor,int32_t *out) {
    const char *at=*cursor;
    int sign=1;
    if(*at=='+'||*at=='-') { if(*at=='-')sign=-1;at++; }
    int hours=0,minutes=0,seconds=0;
    if(!parse_rule_number(&at,167,&hours))return false;
    if(*at==':') {
        at++;
        if(!parse_rule_number(&at,59,&minutes))return false;
        if(*at==':') { at++;if(!parse_rule_number(&at,59,&seconds))return false; }
    }
    *out=sign*(hours*3600+minutes*60+seconds);
    *cursor=at;
    return true;
}

static bool parse_rule_date(const char **cursor,RuleDate *date) {
    const char *at=*cursor;
    date->time=7200;
    if(*at=='J') {
        at++;date->kind='J';
        if(!parse_rule_number(&at,365,&date->day)||date->day<1)return false;
    } else if(*at=='M') {
        at++;date->kind='M';
        if(!parse_rule_number(&at,12,&date->month)||date->month<1||*at++!='.')return false;
        if(!parse_rule_number(&at,5,&date->week)||date->week<1||*at++!='.')return false;
        if(!parse_rule_number(&at,6,&date->day))return false;
    } else {
        date->kind='N';
        if(!parse_rule_number(&at,365,&date->day))return false;
    }
    if(*at=='/') { at++;if(!parse_rule_time(&at,&date->time))return false; }
    *cursor=at;
    return true;
}

static bool parse_rule(const char *text,ZoneRule *rule) {
    const char *at=text;
    int32_t west=0;
    if(!parse_rule_name(&at,rule->standard_name)||!parse_rule_time(&at,&west))return false;
    rule->standard_offset=-west;
    rule->has_daylight=false;
    if(*at=='\0')return true;
    if(!parse_rule_name(&at,rule->daylight_name))return false;
    rule->has_daylight=true;
    rule->daylight_offset=rule->standard_offset+3600;
    if(*at!=','&&*at!='\0') {
        if(!parse_rule_time(&at,&west))return false;
        rule->daylight_offset=-west;
    }
    if(*at=='\0') {
        /* POSIX's default when a rule names daylight time but no dates. */
        rule->start=(RuleDate){.kind='M',.month=3,.week=2,.day=0,.time=7200};
        rule->end=(RuleDate){.kind='M',.month=11,.week=1,.day=0,.time=7200};
        return true;
    }
    if(*at++!=','||!parse_rule_date(&at,&rule->start)||*at++!=','||
       !parse_rule_date(&at,&rule->end))return false;
    return *at=='\0';
}

static int64_t floor_divide(int64_t value,int64_t by) {
    int64_t quotient=value/by;
    if(value%by!=0&&(value<0)!=(by<0))quotient--;
    return quotient;
}

static bool leap_year(int64_t year) { return year%4==0&&(year%100!=0||year%400==0); }

/* Days from 1970-01-01 to the given proleptic Gregorian date. */
static int64_t days_from_civil(int64_t year,int month,int day) {
    year-=month<=2;
    const int64_t era=floor_divide(year,400);
    const int64_t year_of_era=year-era*400;
    const int64_t day_of_year=(153*(month+(month>2?-3:9))+2)/5+day-1;
    const int64_t day_of_era=year_of_era*365+year_of_era/4-year_of_era/100+day_of_year;
    return era*146097+day_of_era-719468;
}

static int64_t civil_year(int64_t days) {
    days+=719468;
    const int64_t era=floor_divide(days,146097);
    const int64_t day_of_era=days-era*146097;
    const int64_t year_of_era=(day_of_era-day_of_era/1460+day_of_era/36524-day_of_era/146096)/365;
    const int64_t day_of_year=day_of_era-(365*year_of_era+year_of_era/4-year_of_era/100);
    const int64_t month_index=(5*day_of_year+2)/153;
    return year_of_era+era*400+(month_index>=10?1:0);
}

/* The wall-clock seconds (counted as if UTC) at which `date` happens in `year`. */
static int64_t rule_date_wall(const RuleDate *date,int64_t year) {
    static const int month_days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    int64_t day=days_from_civil(year,1,1);
    if(date->kind=='J') {
        day+=date->day-1+(leap_year(year)&&date->day>=60?1:0);
    } else if(date->kind=='N') {
        day+=date->day;
    } else {
        const int64_t first=days_from_civil(year,date->month,1);
        const int64_t first_weekday=((first+4)%7+7)%7;  /* 1970-01-01 was a Thursday */
        int month_day=1+(int)((date->day-first_weekday+7)%7)+(date->week-1)*7;
        const int length=month_days[date->month-1]+(date->month==2&&leap_year(year)?1:0);
        while(month_day>length)month_day-=7;
        day=first+month_day-1;
    }
    return day*86400+date->time;
}

static DiamondZoneInfo rule_at(const ZoneRule *rule,int64_t epoch) {
    DiamondZoneInfo standard={.offset=rule->standard_offset,.dst=false,.abbreviation=rule->standard_name};
    if(!rule->has_daylight)return standard;
    const int64_t year=civil_year(floor_divide(epoch+rule->standard_offset,86400));
    const int64_t start=rule_date_wall(&rule->start,year)-rule->standard_offset;
    const int64_t end=rule_date_wall(&rule->end,year)-rule->daylight_offset;
    const bool daylight=start<end?(epoch>=start&&epoch<end):!(epoch>=end&&epoch<start);
    if(!daylight)return standard;
    return (DiamondZoneInfo){.offset=rule->daylight_offset,.dst=true,.abbreviation=rule->daylight_name};
}

/* --- Loading --------------------------------------------------------- */

static void free_zone(DiamondTimeZone *zone) {
    if(zone==nullptr)return;
    free(zone->transitions);free(zone->transition_types);free(zone->types);
    free(zone->abbreviations);free(zone);
}

static DiamondTimeZone *parse_zone(const unsigned char *bytes,size_t size,bool *out_no_memory) {
    TzifCounts counts;
    if(!read_counts(bytes,size,&counts))return nullptr;
    const unsigned char version=bytes[4];
    size_t time_size=4;
    const unsigned char *data=bytes+44;
    size_t remaining=size-44;
    size_t block=data_size(&counts,4);
    if(block>remaining)return nullptr;
    if(version>='2') {
        /* Skip the 32-bit block and use the 64-bit one that follows. */
        data+=block;remaining-=block;
        if(!read_counts(data,remaining,&counts))return nullptr;
        data+=44;remaining-=44;
        time_size=8;
        block=data_size(&counts,8);
        if(block>remaining)return nullptr;
    }
    DiamondTimeZone *zone=calloc(1,sizeof *zone);
    if(zone==nullptr) { *out_no_memory=true;return nullptr; }
    zone->transition_count=counts.transitions;
    zone->type_count=counts.types;
    zone->abbreviation_length=counts.characters;
    zone->transitions=malloc((counts.transitions?counts.transitions:1)*sizeof *zone->transitions);
    zone->transition_types=malloc(counts.transitions?counts.transitions:1);
    zone->types=malloc(counts.types*sizeof *zone->types);
    zone->abbreviations=malloc((size_t)counts.characters+1);
    if(zone->transitions==nullptr||zone->transition_types==nullptr||zone->types==nullptr||
       zone->abbreviations==nullptr) {
        free_zone(zone);*out_no_memory=true;return nullptr;
    }
    const unsigned char *at=data;
    for(size_t index=0;index<counts.transitions;index++) {
        zone->transitions[index]=time_size==8?read_i64(at):(int64_t)(int32_t)read_u32(at);
        if(index>0&&zone->transitions[index]<=zone->transitions[index-1]) { free_zone(zone);return nullptr; }
        at+=time_size;
    }
    for(size_t index=0;index<counts.transitions;index++) {
        zone->transition_types[index]=*at++;
        if(zone->transition_types[index]>=counts.types) { free_zone(zone);return nullptr; }
    }
    for(size_t index=0;index<counts.types;index++) {
        const int32_t offset=(int32_t)read_u32(at);
        /* Time's offsets stay within a day, like Time.fixed's. */
        if(offset<=-86400||offset>=86400||at[4]>1||at[5]>=counts.characters) { free_zone(zone);return nullptr; }
        zone->types[index]=(ZoneType){.offset=offset,.dst=at[4]==1,.abbreviation=at[5]};
        at+=6;
    }
    memcpy(zone->abbreviations,at,counts.characters);
    zone->abbreviations[counts.characters]='\0';
    if(time_size==8) {
        const unsigned char *footer=data+block;
        const size_t footer_size=remaining-block;
        if(footer_size>=2&&footer[0]=='\n') {
            const unsigned char *end=memchr(footer+1,'\n',footer_size-1);
            const size_t length=end==nullptr?0:(size_t)(end-footer-1);
            if(end!=nullptr&&length>0&&length<128) {
                char text[128];
                memcpy(text,footer+1,length);text[length]='\0';
                zone->has_rule=parse_rule(text,&zone->rule);
            }
        }
    }
    if(counts.transitions==0&&!zone->has_rule&&counts.types>1) { free_zone(zone);return nullptr; }
    return zone;
}

DiamondZoneLoadStatus diamond_time_zone_load(const char *name,size_t length,
        const DiamondTimeZone **out_zone) {
    *out_zone=nullptr;
    if(!zone_name_valid(name,length))return DIAMOND_ZONE_UNKNOWN;
    pthread_mutex_lock(&zone_cache_lock);
    for(DiamondTimeZone *zone=zone_cache;zone!=nullptr;zone=zone->next) {
        if(strlen(zone->name)==length&&memcmp(zone->name,name,length)==0) {
            pthread_mutex_unlock(&zone_cache_lock);
            *out_zone=zone;
            return DIAMOND_ZONE_LOADED;
        }
    }
    size_t size=0;
    char *bytes=read_zone_file(name,length,&size);
    bool no_memory=false;
    DiamondTimeZone *zone=bytes==nullptr?nullptr:
        parse_zone((const unsigned char *)bytes,size,&no_memory);
    free(bytes);
    if(zone==nullptr) {
        pthread_mutex_unlock(&zone_cache_lock);
        return no_memory?DIAMOND_ZONE_NO_MEMORY:DIAMOND_ZONE_UNKNOWN;
    }
    memcpy(zone->name,name,length);
    zone->name[length]='\0';
    zone->next=zone_cache;
    zone_cache=zone;
    pthread_mutex_unlock(&zone_cache_lock);
    *out_zone=zone;
    return DIAMOND_ZONE_LOADED;
}

static DiamondZoneInfo type_info(const DiamondTimeZone *zone,size_t type) {
    const ZoneType *entry=&zone->types[type];
    return (DiamondZoneInfo){.offset=entry->offset,.dst=entry->dst,
        .abbreviation=zone->abbreviations+entry->abbreviation};
}

DiamondZoneInfo diamond_time_zone_at(const DiamondTimeZone *zone,int64_t epoch) {
    const size_t count=zone->transition_count;
    if(count==0)return zone->has_rule?rule_at(&zone->rule,epoch):type_info(zone,0);
    if(epoch<zone->transitions[0])return type_info(zone,0);
    if(epoch>=zone->transitions[count-1]&&zone->has_rule)return rule_at(&zone->rule,epoch);
    size_t low=0,high=count;  /* the last transition at or before epoch */
    while(high-low>1) {
        const size_t middle=low+(high-low)/2;
        if(zone->transitions[middle]<=epoch)low=middle;
        else high=middle;
    }
    return type_info(zone,zone->transition_types[low]);
}

int64_t diamond_time_zone_from_wall(const DiamondTimeZone *zone,int64_t wall) {
    const int32_t before=diamond_time_zone_at(zone,wall-86400).offset;
    const int32_t after=diamond_time_zone_at(zone,wall+86400).offset;
    const int64_t early=wall-before,late=wall-after;
    const bool early_fits=diamond_time_zone_at(zone,early).offset==before;
    const bool late_fits=diamond_time_zone_at(zone,late).offset==after;
    if(early_fits&&late_fits)return early<late?early:late;
    if(late_fits&&!early_fits)return late;
    return early;
}

#endif
