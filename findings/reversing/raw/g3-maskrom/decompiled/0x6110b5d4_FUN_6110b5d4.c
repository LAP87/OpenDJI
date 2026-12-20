/* FUN_6110b5d4 @ 0x6110b5d4 */

undefined4 FUN_6110b5d4(int param_1)

{
  byte bVar1;
  byte bVar2;
  byte bVar3;
  byte bVar4;
  uint *puVar5;
  uint uVar6;
  uint uVar7;
  
  puVar5 = DAT_6110b690;
  bVar1 = *(byte *)(param_1 + 0x16);
  bVar2 = *(byte *)(param_1 + 0x15);
  *DAT_6110b690 =
       (uint)*(byte *)(param_1 + 10) << 0x10 | (uint)*(byte *)(param_1 + 9) << 8 |
       (uint)*(byte *)(param_1 + 8) | (uint)*(byte *)(param_1 + 0xb) << 0x18;
  bVar3 = *(byte *)(param_1 + 0x14);
  bVar4 = *(byte *)(param_1 + 0x17);
  *(undefined1 *)(param_1 + 0x14) = 0;
  *(undefined1 *)(param_1 + 0x15) = 0;
  *(undefined1 *)(param_1 + 0x16) = 0;
  *(undefined1 *)(param_1 + 0x17) = 0;
  uVar7 = (uint)bVar1 << 0x10 | (uint)bVar2 << 8 | (uint)bVar3 | (uint)bVar4 << 0x18;
  uVar6 = FUN_611025f4(0,param_1);
  if (uVar7 == uVar6) {
    *(byte *)(param_1 + 0x14) = bVar3;
    *(byte *)(param_1 + 0x15) = bVar2;
    *(byte *)(param_1 + 0x16) = bVar1;
    puVar5 = DAT_6110b698;
    *(byte *)(param_1 + 0x17) = bVar4;
    *puVar5 = (uint)*(byte *)(param_1 + 0xe) << 0x10 | (uint)*(byte *)(param_1 + 0xd) << 8 |
              (uint)*(byte *)(param_1 + 0xc) | (uint)*(byte *)(param_1 + 0xf) << 0x18;
    *DAT_6110b69c =
         (uint)*(byte *)(param_1 + 0x12) << 0x10 | (uint)*(byte *)(param_1 + 0x11) << 8 |
         (uint)*(byte *)(param_1 + 0x10) | (uint)*(byte *)(param_1 + 0x13) << 0x18;
    return 0;
  }
  FUN_611070e8(0xffffffff,DAT_6110b694,uVar7,uVar6);
  *(byte *)(param_1 + 0x14) = bVar3;
  *(byte *)(param_1 + 0x15) = bVar2;
  *(byte *)(param_1 + 0x16) = bVar1;
  *(byte *)(param_1 + 0x17) = bVar4;
  *puVar5 = 0;
  return 2;
}

