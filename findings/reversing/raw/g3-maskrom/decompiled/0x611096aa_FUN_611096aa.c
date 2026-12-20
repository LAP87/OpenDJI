/* FUN_611096aa @ 0x611096aa */

int FUN_611096aa(int param_1,int param_2)

{
  char *pcVar1;
  int iVar2;
  
  iVar2 = 0;
  do {
    if (*(char *)(param_1 + iVar2) == '\0') {
      return iVar2;
    }
    pcVar1 = (char *)(param_2 + -1);
    do {
      pcVar1 = pcVar1 + 1;
      if (*pcVar1 == '\0') {
        return iVar2;
      }
    } while (*(char *)(param_1 + iVar2) != *pcVar1);
    iVar2 = iVar2 + 1;
  } while( true );
}

