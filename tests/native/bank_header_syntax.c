#include "Effects/liveprogBank.h"
#include <stddef.h>
typedef int (*CopySignature)(const LiveProgBank *,unsigned int,LiveProgVariableSnapshot *,size_t,size_t *);
_Static_assert(_Generic(&LiveProgBankCopyVariables,CopySignature:1,default:0),"snapshot signature");
_Static_assert(sizeof(((LiveProgVariableSnapshot *)0)->name)==129,"owned bounded name");
int main(void) { LiveProgBank *bank=NULL; LiveProgSlotInfo info={0}; (void)bank; (void)info; return 0; }
