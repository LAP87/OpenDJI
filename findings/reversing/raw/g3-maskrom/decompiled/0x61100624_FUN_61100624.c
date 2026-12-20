/* FUN_61100624 @ 0x61100624 */

undefined4 FUN_61100624(void)

{
  int iVar1;
  undefined4 uVar2;
  undefined4 local_34;
  undefined4 local_30;
  undefined4 local_2c;
  undefined1 auStack_28 [4];
  undefined4 local_24;
  undefined2 local_20;
  undefined1 auStack_1e [8];
  undefined4 local_16;
  
  local_34 = *DAT_611006a8;
  local_30 = 0;
  local_2c = 0;
  FUN_61108834(auStack_28,0,0x16);
  FUN_611087a6(auStack_28,&local_34,4);
  local_24 = 0x16;
  local_20 = FUN_611026e4(auStack_28,8);
  iVar1 = FUN_61102c98(0x2d,&local_30);
  if ((iVar1 == 0) && (iVar1 = FUN_61102c98(0x2e,&local_2c), iVar1 == 0)) {
    FUN_611087a6(auStack_1e,&local_30,8);
    local_16 = FUN_611025f4(0,auStack_28,0x12);
    FUN_611087a6(DAT_611006ac,auStack_28,0x16);
    uVar2 = 0;
  }
  else {
    FUN_611070e8(0xffffffff,DAT_611006b0);
    uVar2 = 0xffffffff;
  }
  return uVar2;
}

