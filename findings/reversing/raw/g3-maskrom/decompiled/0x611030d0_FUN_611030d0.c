/* FUN_611030d0 @ 0x611030d0 */

undefined4 FUN_611030d0(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int *piVar1;
  undefined4 *puVar2;
  int iVar3;
  
  puVar2 = DAT_61103114;
  piVar1 = DAT_6110310c;
  iVar3 = *DAT_6110310c;
  FUN_611070e8(0,DAT_61103110,iVar3,param_1,param_4);
  if (param_1 < iVar3) {
    return puVar2[param_1];
  }
  FUN_611070e8(0xffffffff,DAT_61103118);
  if (*piVar1 < 1) {
    return *puVar2;
  }
  return puVar2[iVar3 + -1];
}

