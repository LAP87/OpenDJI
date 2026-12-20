/* FUN_611025bc @ 0x611025bc */

void FUN_611025bc(uint param_1)

{
  undefined8 uVar1;
  undefined8 uVar2;
  
  uVar1 = FUN_61101308();
  do {
    uVar2 = FUN_61101308();
  } while ((int)((ulonglong)uVar2 >> 0x20) - (int)((ulonglong)uVar1 >> 0x20) ==
           (uint)((uint)uVar2 < (uint)uVar1) && (uint)uVar2 - (uint)uVar1 < param_1);
  return;
}

