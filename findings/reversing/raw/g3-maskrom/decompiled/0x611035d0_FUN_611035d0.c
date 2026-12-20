/* FUN_611035d0 @ 0x611035d0 */

int FUN_611035d0(undefined4 param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  int iVar2;
  undefined4 uVar3;
  undefined4 uVar4;
  undefined4 uVar5;
  
  iVar1 = DAT_61103614;
  uVar3 = param_1;
  uVar4 = param_2;
  uVar5 = param_3;
  (**(code **)(DAT_61103614 + 0x44))(DAT_61103614);
  iVar2 = FUN_61103374(iVar1,param_2,param_3,param_4,uVar3,uVar4,uVar5);
  if (iVar2 == 0) {
    iVar2 = FUN_611034c8(iVar1,param_1,param_2);
  }
  (**(code **)(iVar1 + 0x3c))(DAT_61103614);
  return iVar2;
}

