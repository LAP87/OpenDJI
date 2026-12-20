/* FUN_61102300 @ 0x61102300 */

void FUN_61102300(undefined4 param_1,undefined4 param_2,undefined4 param_3)

{
  undefined4 *puVar1;
  uint uVar2;
  undefined4 *puVar3;
  undefined4 uVar4;
  undefined4 uStack_c;
  undefined4 uStack_8;
  
  puVar3 = (undefined4 *)*DAT_61102368;
  uVar4 = param_1;
  uStack_c = param_2;
  uStack_8 = param_3;
  FUN_61101d18(&uStack_c);
  puVar1 = DAT_6110236c;
  uVar2 = puVar3[8];
  puVar3[0x11] = param_1;
  *puVar1 = 1;
  puVar3[6] = 5;
  if ((uVar2 & 1) == 0) {
    FUN_61102234(puVar3 + 0x12,0,0,5,uVar4);
  }
  else {
    FUN_61101c30(puVar3 + 1);
    *puVar3 = 0;
    if (((int)(puVar3[8] << 0x1e) < 0) && (puVar3[0xd] != 0)) {
      FUN_61108764();
      puVar3[8] = puVar3[8] & 0xffffffdf;
    }
    if ((int)(puVar3[8] << 0x1d) < 0) {
      FUN_61108764(puVar3);
    }
  }
  FUN_61101c7c();
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

