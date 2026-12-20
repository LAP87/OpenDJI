/* FUN_6110482c @ 0x6110482c */

void FUN_6110482c(uint *param_1)

{
  int iVar1;
  bool bVar2;
  
  iVar1 = 0;
  bVar2 = (bool)isCurrentModePrivileged();
  if (bVar2) {
    iVar1 = isIRQinterruptsEnabled();
  }
  bVar2 = -1 < iVar1 << 0x1f;
  if (bVar2) {
    disableIRQinterrupts();
  }
  *param_1 = (uint)bVar2;
  return;
}

