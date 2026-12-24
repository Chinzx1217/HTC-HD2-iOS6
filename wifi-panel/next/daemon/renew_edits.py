"""EDITS for leo-wifi-dhcp: the row 'Renew Lease' of the Wi-Fi page. {file: [(old, new)]}, as in wallpaper\\edits.py.
The page shows the row only while the notification org.htcleo.wifi.renew has the state 1, and posts it. Nothing here waits."""
EDITS = {
    'policy.h': [('void leo_dhcp_child_finished(', 'void leo_dhcp_renew(LeoDHCPPolicy *,leo_u64 now);\nvoid leo_dhcp_child_finished(')],
    'policy.c': [('void leo_dhcp_child_finished(', '''/* asked for by hand: once more from the first attempt; one that is running is the answer already */
void leo_dhcp_renew(LeoDHCPPolicy *s,leo_u64 now) {
 if(!s->eligible||s->child)return;
 s->request_completed=0;s->attempts=0;s->due=now;
}
void leo_dhcp_child_finished(''')],
    'daemon.c': [
        ('int main(void) {\n', '''extern leo_u32 notify_register_check(const char *,int *);
extern leo_u32 notify_set_state(int,leo_u64);
extern leo_u32 notify_check(int,int *);
/* the first check of a new registration always says yes */
static leo_bool renew_wanted(void) {
 static int token;static leo_bool ready;int posted=0;
 if(!ready){
  if(notify_register_check("org.htcleo.wifi.renew",&token))return 0;
  ready=1;(void)notify_check(token,&posted);(void)notify_set_state(token,1);return 0;
 }
 return !notify_check(token,&posted)&&posted;
}
int main(void) {
'''),
        ('  enum LeoDHCPAction action=leo_dhcp_update(&policy,&config,now);\n',
         '  if(renew_wanted())leo_dhcp_renew(&policy,now);\n  enum LeoDHCPAction action=leo_dhcp_update(&policy,&config,now);\n')],
}
