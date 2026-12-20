/* FUN_6110a408 @ 0x6110a408 */

undefined4 FUN_6110a408(int *param_1,int param_2,int param_3,undefined4 param_4,int param_5)

{
  int iVar1;
  byte *pbVar2;
  int iVar3;
  int iVar4;
  undefined4 uVar5;
  undefined1 *puVar6;
  undefined4 *puVar7;
  int iVar8;
  uint uVar9;
  byte local_618 [384];
  uint local_498 [96];
  undefined1 auStack_318 [384];
  undefined1 auStack_198 [388];
  
  if ((((*param_1 == 0x60) && (param_3 == 0x180)) && (param_5 == 0x20)) &&
     ((iVar8 = param_1[0xc2], iVar8 == 3 || (iVar8 == 0x10001)))) {
    iVar3 = 0;
    do {
      local_618[iVar3] = *(byte *)(param_2 + iVar3);
      iVar3 = iVar3 + 1;
    } while (iVar3 != 0x180);
    pbVar2 = local_618 + 0x17c;
    iVar3 = 0;
    do {
      *(uint *)(iVar3 + (int)local_498) =
           (uint)pbVar2[1] << 0x10 | (uint)*pbVar2 << 0x18 | (uint)pbVar2[3] | (uint)pbVar2[2] << 8;
      iVar3 = iVar3 + 4;
      pbVar2 = pbVar2 + -4;
    } while (iVar3 != 0x180);
    if (iVar8 == 0x10001) {
      FUN_6110a214(param_1,auStack_318,local_498,param_1 + 0x62);
      iVar8 = 8;
      do {
        FUN_6110a214(param_1,auStack_198,auStack_318,auStack_318);
        FUN_6110a214(param_1,auStack_318,auStack_198,auStack_198);
        iVar8 = iVar8 + -1;
      } while (iVar8 != 0);
      FUN_6110a214(param_1,auStack_198,auStack_318,local_498);
      puVar6 = auStack_198;
    }
    else if (iVar8 == 3) {
      FUN_6110a214(param_1,auStack_318,local_498,param_1 + 0x62);
      FUN_6110a214(param_1,auStack_198,auStack_318,auStack_318);
      FUN_6110a214(param_1,auStack_318,auStack_198,local_498);
      puVar6 = auStack_318;
    }
    else {
      puVar6 = (undefined1 *)0x0;
    }
    iVar4 = *param_1;
    iVar8 = iVar4 * 4;
    iVar3 = 0;
    do {
      if (iVar4 == 0) break;
      iVar1 = iVar3 + iVar8;
      iVar4 = iVar4 + -1;
      uVar9 = *(uint *)((int)param_1 + iVar3 + iVar8 + 4);
      if (*(uint *)(puVar6 + iVar1 + -4) < uVar9) goto LAB_6110a51c;
      iVar3 = iVar3 + -4;
    } while (*(uint *)(puVar6 + iVar1 + -4) <= uVar9);
    FUN_6110a1e4(param_1,puVar6);
LAB_6110a51c:
    iVar8 = *param_1;
    pbVar2 = local_618;
    puVar7 = (undefined4 *)(puVar6 + iVar8 * 4);
    while( true ) {
      pbVar2 = pbVar2 + 4;
      iVar8 = iVar8 + -1;
      if (iVar8 < 0) break;
      puVar7 = puVar7 + -1;
      uVar5 = *puVar7;
      pbVar2[-4] = (byte)((uint)uVar5 >> 0x18);
      pbVar2[-3] = (byte)((uint)uVar5 >> 0x10);
      pbVar2[-2] = (byte)((uint)uVar5 >> 8);
      pbVar2[-1] = (byte)uVar5;
    }
    uVar5 = FUN_6110a392(local_618,param_4,0x20);
  }
  else {
    uVar5 = 0;
  }
  return uVar5;
}

