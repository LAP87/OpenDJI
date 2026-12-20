/* FUN_611069e0 @ 0x611069e0 */

int FUN_611069e0(int param_1,uint param_2,undefined4 param_3,undefined4 param_4)

{
  uint uVar1;
  uint uVar2;
  
  if ((param_2 != 0) && (param_2 <= *(uint *)(param_1 + 0x20))) {
    FUN_61101b44(param_1,0xffffffff,param_3,*(uint *)(param_1 + 0x20),param_4);
    uVar2 = 0;
    do {
      uVar1 = 0;
      while( true ) {
        if (*(char *)(*(int *)(param_1 + 0x24) + uVar1 + uVar2) != '\0') break;
        uVar1 = uVar1 + 1;
        if (uVar1 == param_2) {
          FUN_61108834(*(int *)(param_1 + 0x24) + uVar2,1);
          FUN_61101bc0(param_1);
          return *(int *)(param_1 + 0x28) + uVar2 * 0x1000;
        }
      }
      uVar2 = uVar1 + uVar2 + 1;
    } while (uVar2 <= *(int *)(param_1 + 0x20) - param_2);
    FUN_61101bc0(param_1);
  }
  return 0;
}

