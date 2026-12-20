/* FUN_6110311c @ 0x6110311c */

void FUN_6110311c(void)

{
  int iVar1;
  byte *pbVar2;
  uint *puVar3;
  
  pbVar2 = (byte *)FUN_611030d0();
  iVar1 = DAT_61103144;
  if (pbVar2 == (byte *)0x0) {
    FUN_611070e8(0xffffffff,DAT_61103140);
    return;
  }
  while( true ) {
    if (pbVar2[3] == 0) break;
    puVar3 = (uint *)((short)(ushort)*pbVar2 * 4 + iVar1);
    *puVar3 = *puVar3 & ~(pbVar2[3] | 0x70000) | (uint)pbVar2[1] | (uint)pbVar2[2] << 0x10;
    pbVar2 = pbVar2 + 4;
  }
  return;
}

