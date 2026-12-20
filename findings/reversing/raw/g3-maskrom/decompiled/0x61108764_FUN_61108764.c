/* FUN_61108764 @ 0x61108764 */

void FUN_61108764(int *param_1,int param_2)

{
  int iVar1;
  int iVar2;
  int local_c;
  
  local_c = param_2;
  FUN_61108654(&local_c);
  iVar1 = DAT_61108790;
  iVar2 = *(int *)(DAT_61108790 + 4);
  *param_1 = DAT_61108790;
  param_1[1] = iVar2;
  **(undefined4 **)(iVar1 + 4) = param_1;
  *(int **)(iVar1 + 4) = param_1;
  *DAT_61108794 = 0;
  if (local_c << 0x1f < 0) {
    enableIRQinterrupts();
  }
  return;
}

