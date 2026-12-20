/* FUN_61109358 @ 0x61109358 */

void FUN_61109358(int param_1,uint param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  int local_1c;
  uint local_18;
  uint local_14;
  
  local_14 = 0;
  local_1c = param_1;
  local_18 = param_2;
  iVar1 = FUN_61108ee0(DAT_61109380,&local_1c,param_3,param_4,param_1);
  if (param_2 <= local_14) {
    param_1 = param_1 + param_2;
  }
  if (param_2 <= local_14) {
    *(undefined1 *)(param_1 + -1) = 0;
  }
  else {
    *(undefined1 *)(param_1 + iVar1) = 0;
  }
  return;
}

