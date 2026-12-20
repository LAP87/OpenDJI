/* FUN_6110966c @ 0x6110966c */

char * FUN_6110966c(char *param_1,int param_2)

{
  char *pcVar1;
  char *pcVar2;
  
  do {
    pcVar1 = param_1;
    if (*pcVar1 == '\0') {
      return (char *)0x0;
    }
    pcVar2 = (char *)(param_2 + -1);
    while( true ) {
      pcVar2 = pcVar2 + 1;
      param_1 = pcVar1 + 1;
      if (*pcVar2 == '\0') break;
      if (*pcVar1 == *pcVar2) {
        return pcVar1;
      }
    }
  } while( true );
}

