/* FUN_6110c0fe @ 0x6110c0fe */

undefined4 FUN_6110c0fe(int param_1)

{
  undefined4 uVar1;
  code *pcVar2;
  
  pcVar2 = *(code **)(*(int *)(param_1 + 4) + 4);
  if (pcVar2 == (code *)0x0) {
    return 0xffffffe8;
  }
  uVar1 = (*pcVar2)();
  return uVar1;
}

