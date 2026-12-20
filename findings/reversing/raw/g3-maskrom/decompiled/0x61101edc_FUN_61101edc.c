/* FUN_61101edc @ 0x61101edc */

undefined4 FUN_61101edc(int param_1,undefined4 param_2)

{
  bool bVar1;
  undefined4 *puVar2;
  int iVar3;
  uint uVar4;
  undefined4 local_14;
  
  uVar4 = 0;
  bVar1 = (bool)isCurrentModePrivileged();
  if (bVar1) {
    uVar4 = isIRQinterruptsEnabled();
  }
  local_14 = param_2;
  FUN_61101d18(&local_14);
  puVar2 = DAT_61101f20;
  iVar3 = *(int *)(param_1 + 0x18);
  *DAT_61101f20 = 1;
  if (iVar3 == 0) {
    *(undefined4 *)(param_1 + 0x18) = 1;
    FUN_61101d64(param_1);
    uVar4 = uVar4 & 1 ^ 1;
  }
  else {
    uVar4 = 0;
  }
  *puVar2 = 0;
  FUN_61101d10(local_14);
  if (uVar4 != 0) {
    FUN_61101e98();
  }
  return 0;
}

