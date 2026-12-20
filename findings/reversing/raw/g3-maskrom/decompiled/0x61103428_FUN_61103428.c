/* FUN_61103428 @ 0x61103428 */

undefined4 FUN_61103428(undefined4 param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  undefined4 uVar2;
  
  iVar1 = DAT_61103450;
  uVar2 = param_4;
  (**(code **)(DAT_61103450 + 0x44))(DAT_61103450);
  uVar2 = FUN_61103374(iVar1,param_1,param_3,param_4,uVar2);
  (**(code **)(iVar1 + 0x3c))(iVar1);
  return uVar2;
}

