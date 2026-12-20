/* FUN_61100b60 @ 0x61100b60 */

void FUN_61100b60(void)

{
  char cVar1;
  char cVar2;
  undefined4 *puVar3;
  
  *DAT_61100b88 = *DAT_61100b88 | 0x1000000;
  puVar3 = DAT_61100b8c;
  *DAT_61100b8c = 0;
  puVar3[-1] = puVar3[-1] | 1;
  cVar1 = isThreadModePrivileged();
  cVar2 = isUsingMainStack();
  FUN_61109434(DAT_61100b90,(cVar2 != '\x01') << 1 | cVar1 != '\x01');
  return;
}

