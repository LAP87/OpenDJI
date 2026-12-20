/* FUN_611058cc @ 0x611058cc */

void FUN_611058cc(int param_1)

{
  char cVar1;
  int iVar2;
  
  FUN_61105d5c();
  FUN_61105a76(param_1,1,2);
  FUN_61105b04(param_1,0,2);
  cVar1 = '\x02';
  iVar2 = param_1;
  do {
    if (*(char *)(iVar2 + 0x49c) != '\0') {
      FUN_611047d4(param_1,cVar1);
    }
    cVar1 = cVar1 + '\x01';
    iVar2 = iVar2 + 0x240;
  } while (cVar1 != '\b');
  return;
}

