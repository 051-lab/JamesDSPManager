#include <stdint.h>
typedef intptr_t INT_PTR;
typedef int32_t EEL_BC_TYPE;
#include "Effects/eel2/eel_bytecode_access.h"
int main(void) { unsigned char bytes[32]; eel_bc_write_i32(bytes+1, 7); return eel_bc_read_i32(bytes+1)!=7; }
