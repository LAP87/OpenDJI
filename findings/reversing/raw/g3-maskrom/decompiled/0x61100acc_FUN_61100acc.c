/* FUN_61100acc @ 0x61100acc */

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

undefined4 FUN_61100acc(void)

{
  bool bVar1;
  int iVar2;
  int iVar3;
  uint uVar4;
  uint uVar5;
  
  disableIRQinterrupts();
  *(undefined4 *)(DAT_61100b58 + 8) = DAT_61100b5c;
  uVar5 = _DAT_e000e004 & 0xf;
  uVar4 = 0;
  do {
    *(undefined4 *)(uVar4 * 4 + -0x1fff1e80) = 0xffffffff;
    *(undefined4 *)(uVar4 * 4 + -0x1fff1d80) = 0xffffffff;
    iVar3 = 0;
    do {
      iVar2 = iVar3 + uVar4 * 0x20;
      iVar3 = iVar3 + 1;
      *(undefined1 *)(iVar2 + -0x1fff1c00) = 0x80;
      iVar2 = DAT_61100b58;
    } while (iVar3 != 0x20);
    uVar4 = uVar4 + 1;
  } while (uVar4 < uVar5 + 1);
  bVar1 = (bool)isCurrentModePrivileged();
  if (bVar1) {
    setBasePriority(0);
  }
  *(uint *)(DAT_61100b58 + 0xc) = *(uint *)(DAT_61100b58 + 0xc) & 0xf8ff | 0x5fa0000;
  *(uint *)(iVar2 + 0x24) = *(uint *)(iVar2 + 0x24) | 0x70000;
  *(undefined1 *)(iVar2 + 0x1f) = 0xe0;
  *(undefined1 *)(iVar2 + 0x22) = 0xe0;
  *(undefined1 *)(iVar2 + 0x23) = 0x80;
  *(undefined1 *)(iVar2 + 0x20) = 0x80;
  return 3;
}

