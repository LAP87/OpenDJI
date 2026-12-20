/* FUN_61103a48 @ 0x61103a48 */

undefined4 FUN_61103a48(int param_1)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  
  if (param_1 != 0) {
    iVar1 = FUN_61109468(param_1,DAT_61103a84,4);
    if (iVar1 == 0) {
      if (*(int *)(param_1 + 0xc) != 0x24) {
        return 0;
      }
      iVar3 = *(int *)(param_1 + 0x10);
      *(undefined4 *)(param_1 + 0x10) = 0;
      iVar1 = FUN_611025f4(0,param_1);
      if (iVar1 == iVar3) {
        *(int *)(param_1 + 0x10) = iVar1;
        return 1;
      }
      uVar2 = DAT_61103a8c;
    }
    else {
      uVar2 = DAT_61103a88;
    }
    FUN_611070e8(1,uVar2);
  }
  return 0;
}

