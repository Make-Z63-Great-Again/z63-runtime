/* Generic STA service. No IPCU transport has been bound on hardware.
 * The opt-in test implementation never accesses a radio or retains a password. */
#ifndef C200_WIFI_QEMU_TEST
#define C200_WIFI_QEMU_TEST 0
#endif

#if C200_WIFI_QEMU_TEST
static z63_status_t wifi_connect(const char *ssid, uint32_t auth, const char *pass,
                                 uint32_t hidden)
{
 z63_wifi_status_t next={.state=Z63_WIFI_CONNECTING};
 char checked[Z63_WIFI_PASS_MAX+1];
 if(!ssid||!*ssid||!pass||auth>Z63_WIFI_WEP||hidden>1||
    ((auth==Z63_WIFI_OPEN)!=!*pass)||
    !string_copy(next.ssid,ssid,sizeof(next.ssid))||
    !string_copy(checked,pass,sizeof(checked)))return Z63_ERR_INVALID;
 STATE->wifi_status=next;
 STATE->wifi_ready=ble_uptime_ms()+600;
 return Z63_OK;
}
static z63_status_t wifi_disconnect(void)
{
 memset(&STATE->wifi_status,0,sizeof(STATE->wifi_status));
 return Z63_OK;
}
static z63_status_t wifi_get_status(z63_wifi_status_t *out)
{
 if(!out)return Z63_ERR_INVALID;
 if(STATE->wifi_status.state==Z63_WIFI_CONNECTING&&ble_uptime_ms()>=STATE->wifi_ready)
  STATE->wifi_status.state=Z63_WIFI_CONNECTED;
 *out=STATE->wifi_status;
 return Z63_OK;
}
#else
static z63_status_t wifi_connect(const char *ssid, uint32_t auth, const char *pass,
                                 uint32_t hidden)
{
 (void)ssid;(void)auth;(void)pass;(void)hidden;
 return Z63_ERR_UNAVAILABLE;
}
static z63_status_t wifi_disconnect(void){return Z63_ERR_UNAVAILABLE;}
static z63_status_t wifi_get_status(z63_wifi_status_t *out)
{
 if(out)memset(out,0,sizeof(*out));
 return Z63_ERR_UNAVAILABLE;
}
#endif
