/* FUN_61103de0 @ 0x61103de0 */

int FUN_61103de0(int *param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  if (((param_1 != (int *)0x0) && (param_2 != 0)) && (param_1[1] != -1)) {
    iVar3 = param_1[3];
    iVar2 = *(int *)(*param_1 + 0xc) + *param_1;
    while (iVar3 != 0) {
      if (iVar2 == 0) {
        FUN_611070e8(1,DAT_61103e3c);
      }
      else if ((*(short *)(param_2 + 2) == *(short *)(iVar2 + 2)) &&
              (iVar1 = FUN_61109468(iVar2 + 8,param_2 + 8,*(short *)(param_2 + 2),
                                    *(short *)(iVar2 + 2),param_4), iVar1 == 0)) {
        return iVar2;
      }
      iVar1 = FUN_61103a90(iVar2);
      iVar3 = iVar3 + -1;
      if (iVar1 < 0) {
        return 0;
      }
      iVar2 = iVar2 + iVar1;
    }
  }
  return 0;
}

