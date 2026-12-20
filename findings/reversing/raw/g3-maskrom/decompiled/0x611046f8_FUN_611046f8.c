/* FUN_611046f8 @ 0x611046f8 */

void FUN_611046f8(uint *param_1)

{
  uint uVar1;
  uint uVar2;
  uint uVar3;
  
  uVar1 = *param_1;
  FUN_611070e8(0xffffffff,DAT_611047a0);
  FUN_611070e8(0xffffffff,DAT_611047a4,*param_1);
  uVar3 = (uVar1 & 0x3ff) >> 6;
  FUN_611070e8(0xffffffff,DAT_611047ac,uVar3,*(undefined4 *)(DAT_611047a8 + uVar3 * 4));
  uVar2 = (uVar1 & 0xfffff) >> 0xc;
  FUN_611070e8(0xffffffff,DAT_611047b0,(uVar1 & 0x3f) >> 1);
  uVar3 = uVar2 & 3;
  FUN_611070e8(0xffffffff,DAT_611047b8,uVar3,*(undefined4 *)(DAT_611047b4 + uVar3 * 4));
  FUN_611070e8(0xffffffff,DAT_611047bc,uVar2 & 0xf);
  FUN_611070e8(0xffffffff,DAT_611047c0,uVar1 >> 0x10 & 0x7f);
  FUN_611070e8(0xffffffff,DAT_611047c4,uVar1 >> 0x10);
  uVar3 = (uVar1 & 0xfffffff) >> 0x18;
  FUN_611070e8(0xffffffff,DAT_611047cc,uVar3,*(undefined4 *)(DAT_611047c8 + uVar3 * 4));
  FUN_611070e8(0xffffffff,DAT_611047d0);
  return;
}

