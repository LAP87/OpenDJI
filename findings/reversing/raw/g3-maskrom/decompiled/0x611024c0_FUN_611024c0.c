/* FUN_611024c0 @ 0x611024c0 */

void FUN_611024c0(int param_1,int param_2,undefined4 param_3,undefined4 param_4,undefined4 param_5)

{
  undefined4 *puVar1;
  int iVar2;
  int local_1c;
  
  local_1c = param_2;
  if ((*(int *)(param_1 + 4) != 0) || (*(int *)(param_1 + 8) != 0)) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  iVar2 = FUN_61101270();
  *(undefined4 *)(param_1 + 0x14) = param_4;
  *(int *)(param_1 + 0xc) = iVar2 + param_2;
  *(undefined4 *)(param_1 + 0x18) = param_5;
  puVar1 = DAT_61102514;
  *(undefined4 *)(param_1 + 0x10) = param_3;
  FUN_611023cc(&local_1c);
  *puVar1 = 1;
  FUN_611023e0(param_1);
  *puVar1 = 0;
  if (local_1c << 0x1f < 0) {
    enableIRQinterrupts();
  }
  return;
}

