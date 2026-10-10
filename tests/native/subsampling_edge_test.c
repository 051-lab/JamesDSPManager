/* Catches zero-frequency invalid operations; fixtures from pinned Linux70ddb33. */
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define REQUIRE(c) do { if(!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c);exit(1); } } while(0)
extern void subsamplingCal(unsigned int,double,double*,unsigned int*);
static const double frequencies[3][17]={
{0,0.03125,0.0625,0.09375,0.125,0.15625,0.1875,0.21875,0.25,0.28125,0.3125,0.34374999999999994,0.375,0.40625000000000006,0.4375,0.46874999999999994,0.5},
{0,0.013428080432332009,0.027069883370592258,0.041151302781139446,0.055923809533850115,0.07168046617052902,0.088776194150609875,0.10765425915086556,0.12888105840915659,0.15319041494790914,0.18153451517886618,0.21512591531009528,0.25542227108483717,0.30393777302761593,0.36168125073080526,0.42809664979914164,0.5},
{0,0.071903350200858224,0.13831874926919469,0.19606222697238407,0.2445777289151628,0.28487408468990466,0.31846548482113379,0.34680958505209081,0.37111894159084341,0.39234574084913448,0.41122380584939011,0.42831953382947097,0.44407619046614988,0.45884869721886057,0.47293011662940776,0.48657191956766799,0.5},
};
static const unsigned factors[3][16]={
{10,5,4,3,2,4,4,3,3,4,4,2,3,4,5,8},
{24,12,8,6,5,9,7,6,5,4,1,3,1,2,2,3},
{4,2,2,1,3,1,4,5,6,7,9,5,6,8,12,18},
};
int main(void) {
 const double alpha[]={0,-.4,.4};
 for(unsigned j=0;j<3;j++) {
  struct { double before,f[17],after; } f={12345,{0},54321};
  struct { unsigned before,s[16],after; } s={0x12345678,{0},0x87654321};
  REQUIRE(feclearexcept(FE_ALL_EXCEPT)==0);
  subsamplingCal(16,alpha[j],f.f,s.s);
  REQUIRE(!(fetestexcept(FE_INVALID|FE_DIVBYZERO)));
  REQUIRE(f.before==12345 && f.after==54321 && s.before==0x12345678 && s.after==0x87654321);
  REQUIRE(f.f[0]==0);
  for(unsigned k=0;k<17;k++) { REQUIRE(isfinite(f.f[k]));REQUIRE(fabs(f.f[k]-frequencies[j][k])<=1e-12);if(k) REQUIRE(f.f[k]>f.f[k-1]); }
  for(unsigned k=0;k<16;k++) REQUIRE(s.s[k]==factors[j][k]);
 }
 puts("subsampling edge/reference/canaries passed");return 0;
}
