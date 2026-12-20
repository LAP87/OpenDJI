/* FUN_61108730 @ 0x61108730 */

int FUN_61108730(int param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  int extraout_r2;
  int extraout_r3;
  int iVar2;
  
  iVar1 = *(int *)(DAT_6110875c + 4);
  iVar2 = DAT_6110875c;
  if (iVar1 != DAT_6110875c) {
    FUN_61108668();
    iVar1 = extraout_r2;
    iVar2 = extraout_r3;
  }
  iVar1 = FUN_6110beb8(param_2 * param_1,0,iVar1,iVar2,param_4);
  if (iVar1 != 0) {
    FUN_61108834(iVar1,0,param_2 * param_1);
  }
  return iVar1;
}

