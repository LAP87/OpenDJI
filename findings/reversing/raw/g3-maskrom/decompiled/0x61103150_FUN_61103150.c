/* FUN_61103150 @ 0x61103150 */

undefined4 *
FUN_61103150(undefined4 param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  undefined4 extraout_r2;
  undefined4 *puVar2;
  undefined4 *extraout_r3;
  undefined4 *puVar3;
  
  puVar3 = (undefined4 *)*DAT_6110316c;
  puVar2 = DAT_6110316c;
  while ((puVar3 != (undefined4 *)0x0 &&
         (iVar1 = FUN_6110958c(param_1,*puVar3,param_3,puVar2,param_4), iVar1 != 0))) {
    puVar3 = (undefined4 *)puVar3[6];
    puVar2 = extraout_r3;
    param_3 = extraout_r2;
  }
  return puVar3;
}

