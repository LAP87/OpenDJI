/* FUN_6110a322 @ 0x6110a322 */

void FUN_6110a322(int param_1,uint param_2,undefined4 param_3,uint param_4)

{
  uint uVar1;
  uint uVar2;
  undefined1 auStack_a0 [3];
  char acStack_9d [61];
  byte local_60 [64];
  
  FUN_61108834(auStack_a0,0,0x40);
  FUN_611087a6(auStack_a0,param_3,param_4);
  for (; 0 < (int)param_2; param_2 = param_2 - uVar2) {
    FUN_6110aad8(auStack_a0,param_4 + 4,local_60);
    uVar2 = 0;
    if (param_2 < param_4) {
      uVar1 = param_2;
    }
    else {
      uVar1 = param_4;
    }
    for (; uVar2 != uVar1; uVar2 = uVar2 + 1) {
      *(byte *)(param_1 + uVar2) = *(byte *)(param_1 + uVar2) ^ local_60[uVar2];
    }
    param_1 = param_1 + uVar2;
    acStack_9d[param_4] = acStack_9d[param_4] + '\x01';
  }
  return;
}

