/* thunk_FUN_61106850 @ 0x61105d98 */

undefined4 thunk_FUN_61106850(void)

{
  uint uVar1;
  uint *puVar2;
  uint *puVar3;
  int iVar4;
  int iVar5;
  bool bVar6;
  
  puVar3 = DAT_61106904;
  iVar4 = DAT_61106900;
  uVar1 = DAT_611068f8;
  *DAT_611068fc = DAT_611068f8;
  do {
    puVar2 = DAT_61106910;
    iVar5 = DAT_61106900;
    if ((DAT_611068f8 & *puVar3) == uVar1) {
      if (0 < iVar4) {
        *DAT_6110690c = *DAT_6110690c | 0x7f;
        *DAT_61106914 = 0xf00000;
        goto LAB_6110689c;
      }
      break;
    }
    FUN_611025bc(10);
    bVar6 = iVar4 != 0;
    iVar4 = iVar4 + -1;
  } while (bVar6);
  goto LAB_6110687a;
  while( true ) {
    FUN_611025bc(10);
    bVar6 = iVar5 == 0;
    iVar5 = iVar5 + -1;
    if (bVar6) break;
LAB_6110689c:
    puVar3 = DAT_61106918;
    if ((*puVar2 & 0xf00000) == 0xf00000) {
      if (0 < iVar5) {
        *DAT_61106918 = *DAT_61106918 & 0xfffffffd;
        *DAT_6110691c = *DAT_6110691c | 0x80000000;
        *puVar3 = *puVar3 | 2;
        puVar3 = puVar3 + 0x400;
        *puVar3 = *puVar3 & 0xfffffffd;
        *DAT_61106920 = *DAT_61106920 | 0x80000000;
        *puVar3 = *puVar3 | 2;
        return 0;
      }
      break;
    }
  }
LAB_6110687a:
  FUN_61109434(DAT_61106908);
  return 0xffffffff;
}

