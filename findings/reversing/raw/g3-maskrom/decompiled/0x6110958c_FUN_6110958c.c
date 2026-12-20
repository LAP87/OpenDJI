/* FUN_6110958c @ 0x6110958c */

int FUN_6110958c(int param_1,int param_2)

{
  char *pcVar1;
  int iVar2;
  char cVar3;
  
  iVar2 = 0;
  do {
    pcVar1 = (char *)(param_1 + iVar2);
    cVar3 = *pcVar1 - *(char *)(param_2 + iVar2);
    if (cVar3 != '\0') break;
    iVar2 = iVar2 + 1;
  } while (*pcVar1 != '\0');
  return (int)cVar3;
}

