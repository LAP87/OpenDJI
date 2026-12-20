/* FUN_6110c0ec @ 0x6110c0ec */

undefined4 FUN_6110c0ec(int param_1)

{
  undefined4 uVar1;
  
  if ((code *)**(undefined4 **)(param_1 + 4) == (code *)0x0) {
    return 0xffffffe8;
  }
  uVar1 = (*(code *)**(undefined4 **)(param_1 + 4))();
  return uVar1;
}

