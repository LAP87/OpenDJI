/* FUN_61109468 @ 0x61109468 */

int FUN_61109468(int param_1,int param_2,int param_3)

{
  int iVar1;
  char cVar2;
  
  iVar1 = 0;
  do {
    if (iVar1 == param_3) {
      cVar2 = '\0';
      break;
    }
    cVar2 = *(char *)(param_1 + iVar1) - *(char *)(param_2 + iVar1);
    iVar1 = iVar1 + 1;
  } while (cVar2 == '\0');
  return (int)cVar2;
}

