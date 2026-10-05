/* Standalone observation adapter; the package evaluator owns assertions. */
#include "probe_support.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <string.h>
static size_t positive(const char *text, char **end) {
    PROBE_REQUIRE(isdigit((unsigned char)*text));
    errno=0; unsigned long value=strtoul(text,end,10);
    PROBE_REQUIRE(!errno && value>0 && value<=1000000);
    return (size_t)value;
}
static float observed(JamesDSPLib *dsp,const char *name) {
    float value;
    PROBE_REQUIRE(probe_observe_variable(dsp,name,&value) && isfinite(value));
    return value;
}
int main(int argc,char **argv) {
    if (argc!=9 || strcmp(argv[1],"--source") || strcmp(argv[3],"--capacity") ||
        strcmp(argv[5],"--rate") || strcmp(argv[7],"--frames")) {
        fprintf(stderr,"usage: four_stage_probe --source PATH --capacity N --rate HZ --frames N,N,...\n");
        return EXIT_FAILURE;
    }
    char *end;
    size_t capacity=positive(argv[4],&end); PROBE_REQUIRE(!*end);
    errno=0; float rate=strtof(argv[6],&end);
    PROBE_REQUIRE(!errno && end!=argv[6] && !*end && isfinite(rate) && rate>0 && rate<=768000);
    size_t frames[1024], count=0, total=0;
    const char *cursor=argv[8];
    while (*cursor) {
        PROBE_REQUIRE(count<1024);
        frames[count]=positive(cursor,&end);
        PROBE_REQUIRE(frames[count]<=capacity && (!*end || *end==','));
        total+=frames[count++]; PROBE_REQUIRE(total<=1000000);
        cursor=end;
        if (*cursor==',') { ++cursor; PROBE_REQUIRE(*cursor); }
    }
    PROBE_REQUIRE(count);
    FILE *file=fopen(argv[2],"rb"); PROBE_REQUIRE(file);
    PROBE_REQUIRE(!fseek(file,0,SEEK_END)); long length=ftell(file);
    PROBE_REQUIRE(length>0 && length<=1000000 && !fseek(file,0,SEEK_SET));
    char *source=calloc((size_t)length+1,1); PROBE_REQUIRE(source);
    PROBE_REQUIRE(fread(source,1,(size_t)length,file)==(size_t)length);
    PROBE_REQUIRE(!fclose(file));
    /* Reject embedded NUL instead of silently executing a truncated source. */
    PROBE_REQUIRE(strlen(source)==(size_t)length);
    JamesDSPLib dsp; char error[512];
    PROBE_REQUIRE(probe_fixture_init(&dsp,rate));
    int loaded=LiveProgStringParser(&dsp,source,error,sizeof(error));
    free(source);
    if (loaded!=1) {
        fprintf(stderr,"load failed: %s\n",error);
        puts("{\"schema_version\":1,\"native_status\":1,\"load_outcome\":\"failure\"}");
        probe_fixture_destroy(&dsp); return EXIT_FAILURE;
    }
    LiveProgEnable(&dsp);
    PROBE_REQUIRE(probe_fixture_prepare(&dsp,capacity));
    printf("{\"schema_version\":1,\"load_outcome\":\"success\",\"enabled\":%s,\"prepared_capacity\":%zu,\"effective_rate\":%.9g,\"operations\":[\"load\",\"enable\",\"prepare\"",
        dsp.liveprogEnabled?"true":"false",dsp.blockSizeMax,observed(&dsp,"srate"));
    for (size_t i=0;i<count;i++) printf(",\"process\"");
    printf("],\"blocks\":[");
    for (size_t b=0;b<count;b++) {
        for (size_t i=0;i<frames[b];i++) { dsp.tmpBuffer[0][i]=0.2f; dsp.tmpBuffer[1][i]=-0.4f; }
        LiveProgProcess(&dsp,frames[b]);
        printf("%s{\"frames\":%zu,\"output\":[",b?",":"",frames[b]);
        for (size_t i=0;i<frames[b];i++) {
            PROBE_REQUIRE(isfinite(dsp.tmpBuffer[0][i]) && isfinite(dsp.tmpBuffer[1][i]));
            printf("%s[%.9g,%.9g]",i?",":"",dsp.tmpBuffer[0][i],dsp.tmpBuffer[1][i]);
        }
        printf("],\"counters\":{\"blocks\":%.9g,\"samples\":%.9g,\"rate_gain\":%.9g}}",
            observed(&dsp,"blocks"),observed(&dsp,"samples"),observed(&dsp,"rate_gain"));
    }
    probe_fixture_destroy(&dsp);
    printf("],\"native_status\":0}\n");
    return ferror(stdout)?EXIT_FAILURE:EXIT_SUCCESS;
}
