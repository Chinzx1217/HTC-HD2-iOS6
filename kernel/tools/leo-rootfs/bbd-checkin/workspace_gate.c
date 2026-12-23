/* The second original SpringBoard check-in, for the workspace connection.
 * Only BKWorkspaceServerManager's initial connection check is redirected.
 * Preserve the original XPC policy first; compatibility uses its real peer
 * audit token and the same pinned, signed com.apple.backboard.client manifest.
 */
typedef unsigned int workspace_u32;
extern int original_workspace_helper(const void *,const void *);
extern int original_connection_audit(const void *,workspace_u32 *);
extern int original_springboard_gate(const workspace_u32 *);
int workspace_checkin_gate(const void *connection,const void *key)
{
    workspace_u32 token[8]; /* Native getter copies all eight words. */
    if(!connection)return 0;
    if(original_workspace_helper(connection,key)&0xff)return 1;
    if(!original_connection_audit(connection,token))return 0;
    return original_springboard_gate(token);
}
