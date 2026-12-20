/* FUN_611023a8 @ 0x611023a8 */

bool FUN_611023a8(undefined4 param_1,undefined4 param_2,undefined4 param_3)

{
  undefined4 *puVar1;
  int iVar2;
  
  puVar1 = DAT_611023c8;
  *DAT_611023c8 = 1;
  iVar2 = FUN_61102374(param_3,0xfffffff3);
  *puVar1 = 0;
  return -1 < iVar2;
}

