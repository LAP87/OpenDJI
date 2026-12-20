/* FUN_61103252 @ 0x61103252 */

uint FUN_61103252(int param_1,uint param_2,undefined4 param_3)

{
  uint uVar1;
  undefined4 uStack_c;
  undefined4 uStack_8;
  
  uStack_c = param_2;
  uStack_8 = param_3;
  uVar1 = (**(code **)(param_1 + 0x28))
                    (param_1,5,(int)&uStack_c + 3,*(code **)(param_1 + 0x28),param_1);
  if (uVar1 == 0) {
    uVar1 = uStack_c >> 0x18 & 3;
  }
  return uVar1;
}

