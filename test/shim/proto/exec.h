/* the few functions of exec that cards.c uses, made by cards_test.c */
#include <exec/types.h>
#include <exec/ports.h>
APTR AllocVec(ULONG, ULONG); void FreeVec(APTR); struct Library *OpenLibrary(STRPTR, ULONG); void CloseLibrary(struct Library *);
struct MsgPort *CreateMsgPort(void); void DeleteMsgPort(struct MsgPort *); void Forbid(void); void Permit(void); struct Node *FindName(struct List *, STRPTR);
extern struct ExecBase *SysBase;
#include <exec/io.h>
BYTE OpenDevice(STRPTR, ULONG, struct IORequest *, ULONG); void CloseDevice(struct IORequest *); void BeginIO(struct IORequest *); BYTE SendIO(struct IORequest *); BYTE WaitIO(struct IORequest *);
void AbortIO(struct IORequest *); struct IORequest *CheckIO(struct IORequest *); struct Message *GetMsg(struct MsgPort *); void Disable(void); void Enable(void);
