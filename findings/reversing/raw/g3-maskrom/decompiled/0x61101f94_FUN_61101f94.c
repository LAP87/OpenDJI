/* FUN_61101f94 @ 0x61101f94 */

void FUN_61101f94(undefined4 param_1)

{
  undefined4 *puVar1;
  undefined4 uVar2;
  int iVar3;
  undefined4 local_30;
  undefined1 auStack_2c [28];
  
  puVar1 = DAT_61101fd8;
  iVar3 = *DAT_61101fd4;
  FUN_6110251c(auStack_2c);
  FUN_61101d18(&local_30);
  uVar2 = DAT_61101fdc;
  *puVar1 = 1;
  FUN_61102534(auStack_2c,param_1,uVar2,iVar3);
  *(undefined4 *)(iVar3 + 0x18) = 4;
  FUN_61101c7c();
  *puVar1 = 0;
  FUN_61101d10(local_30);
  return;
}

