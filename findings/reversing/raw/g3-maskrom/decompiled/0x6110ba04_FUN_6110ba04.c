/* FUN_6110ba04 @ 0x6110ba04 */

int FUN_6110ba04(undefined4 param_1,int *param_2,undefined4 param_3,undefined4 param_4)

{
  int *piVar1;
  int iVar2;
  undefined4 uVar3;
  int iVar4;
  
  if (param_2 == (int *)0x0) {
    FUN_611070e8(0xffffffff,DAT_6110bab8,param_3,param_4,param_4);
    return 1;
  }
  FUN_611070e8(1,DAT_6110babc,param_3,param_4,param_4);
  if ((*param_2 == DAT_6110bac0) && (param_2[1] == DAT_6110bac4)) {
    FUN_6110b5d4(param_2);
  }
  piVar1 = DAT_6110bac8;
  iVar4 = *DAT_6110bac8 * 0x80 + 0x100;
  iVar2 = FUN_611035d0(param_2,iVar4,0x80000,0);
  if (iVar2 == 0) {
    iVar2 = FUN_611035d0(param_2,iVar4,0x90000,0);
    if (iVar2 == 0) {
      FUN_611070e8(1,DAT_6110bad8);
      *piVar1 = 0;
      iVar2 = FUN_6110b6a0(0x80000);
      if (iVar2 == 0) {
        iVar2 = FUN_6110b6a0(0x90000);
        if (iVar2 == 0) {
          return 0;
        }
        uVar3 = DAT_6110bae0;
      }
      else {
        uVar3 = DAT_6110badc;
      }
      goto LAB_6110ba9a;
    }
    uVar3 = DAT_6110bad0;
  }
  else {
    uVar3 = DAT_6110bacc;
  }
  FUN_611070e8(0xffffffff,uVar3);
  uVar3 = DAT_6110bad4;
LAB_6110ba9a:
  FUN_611070e8(0xffffffff,uVar3);
  return iVar2;
}

