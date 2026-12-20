/* FUN_6110c072 @ 0x6110c072 */

void FUN_6110c072(uint *param_1)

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

