/* FUN_6110b454 @ 0x6110b454 */

undefined4 FUN_6110b454(int param_1)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  if (param_1 == 0) {
    iVar3 = *DAT_6110b498;
    iVar1 = DAT_6110b49c;
  }
  else {
    if (param_1 != 1) {
      FUN_611070e8(0xffffffff,DAT_6110b4a8,param_1);
      return 0xffffffff;
    }
    iVar3 = *DAT_6110b4a0;
    iVar1 = DAT_6110b4a4;
  }
  for (iVar2 = 0; iVar2 < iVar3; iVar2 = iVar2 + 1) {
    FUN_6110b560(*(undefined4 *)(iVar1 + 0x10),iVar1,0x10);
    iVar1 = iVar1 + 0x18;
  }
  return 0;
}

