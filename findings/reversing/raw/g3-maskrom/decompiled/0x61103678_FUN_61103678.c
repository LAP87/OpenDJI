/* FUN_61103678 @ 0x61103678 */

undefined4 FUN_61103678(undefined4 param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  
  if (param_2 == 0) {
    iVar3 = FUN_61103630(param_1,5,param_3,param_4,param_4);
    if (iVar3 << 0x1f < 0) {
LAB_6110368e:
      uVar2 = FUN_61103630(param_1,0);
      return uVar2;
    }
  }
  else {
    iVar3 = 0xffff;
    do {
      iVar1 = FUN_61103630(param_1,5);
      if (iVar1 << 0x1f < 0) goto LAB_6110368e;
      FUN_611025bc(1);
      iVar3 = iVar3 + -1;
    } while (iVar3 != 0);
  }
  return 0xffffffff;
}

