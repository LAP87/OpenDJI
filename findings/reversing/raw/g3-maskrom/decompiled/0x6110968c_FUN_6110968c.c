/* FUN_6110968c @ 0x6110968c */

byte * FUN_6110968c(byte *param_1,uint param_2)

{
  byte *pbVar1;
  byte *pbVar2;
  
  pbVar2 = param_1;
  if (param_2 != 0) {
    pbVar2 = (byte *)0x0;
  }
  while( true ) {
    pbVar1 = param_1;
    if (*pbVar1 == 0) break;
    param_1 = pbVar1 + 1;
    if (*pbVar1 == param_2) {
      pbVar2 = pbVar1;
    }
  }
  return pbVar2;
}

