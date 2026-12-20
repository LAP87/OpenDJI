/* FUN_611000e4 @ 0x611000e4 */

void FUN_611000e4(int param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  if (param_1 != 1) {
    FUN_611070e8(0xffffffff,DAT_61100124,param_2,param_4,param_4);
    disableIRQinterrupts();
    if (param_2 == 9) {
      FUN_611000bc();
    }
    do {
      FUN_61100b94();
    } while( true );
  }
  FUN_611070e8(1,DAT_61100128,param_3,param_4,param_4);
  disableIRQinterrupts();
  if ((param_2 == 7) || (param_2 == 0xb)) {
    FUN_611000bc();
  }
  do {
                    /* WARNING: Do nothing block with infinite loop */
  } while( true );
}

