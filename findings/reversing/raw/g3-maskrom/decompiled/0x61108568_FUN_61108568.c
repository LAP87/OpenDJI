/* FUN_61108568 @ 0x61108568 */

void FUN_61108568(void)

{
  int iVar1;
  int iVar2;
  undefined4 local_40 [13];
  
  local_40[0] = *(undefined4 *)(DAT_611085b8 + 8);
  local_40[1] = *(undefined4 *)(DAT_611085b8 + 0xc);
  local_40[2] = *(undefined4 *)(DAT_611085b8 + 0x10);
  local_40[3] = *(undefined4 *)(DAT_611085b8 + 0x14);
  local_40[4] = *(undefined4 *)(DAT_611085b8 + 0x18);
  local_40[5] = *(undefined4 *)(DAT_611085b8 + 0x1c);
  local_40[6] = *(undefined4 *)(DAT_611085b8 + 0x20);
  local_40[7] = *(undefined4 *)(DAT_611085b8 + 0x24);
  local_40[8] = *(undefined4 *)(DAT_611085b8 + 0x28);
  local_40[9] = *(undefined4 *)(DAT_611085b8 + 0x2c);
  local_40[10] = *(undefined4 *)(DAT_611085b8 + 0x30);
  local_40[0xb] = *(undefined4 *)(DAT_611085b8 + 0x34);
  iVar1 = 0;
  do {
    iVar2 = iVar1 + 8;
    FUN_6110749c(*(undefined4 *)((int)local_40 + iVar1),*(undefined4 *)((int)local_40 + iVar1 + 4));
    iVar1 = iVar2;
  } while (iVar2 != 0x30);
  FUN_611074c8(DAT_611085bc,DAT_611085c0);
  FUN_611074c8(DAT_611085c4,DAT_611085c8);
  FUN_611074c8(DAT_611085cc,DAT_611085d0);
  return;
}

