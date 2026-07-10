## 这个是 命令行 日志

```
goldfish-armv8a-ap> ifup eth0
ifup eth0...OK
goldfish-armv8a-ap> renew eth0
goldfish-armv8a-ap> renew eth0
goldfish-armv8a-ap> smart_home "打开客厅灯" 
=== Smart Home Agent Demo ===
backend: api.deepseek.com/v1/chat/completions model=deepseek-v4-flash
input: 打开客厅灯


      +0ms |  RUN_START  | iter=0  | start
       4ms | ITERATION   | iter=1  | err=0 | step
       7ms | MODEL_REQ   | iter=1  | err=0 | request
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=5117 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=963, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=963
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=1255
    3043ms | MODEL_RESP  | iter=1  | err=0 | ok
    3044ms | TOOL_CALL   | iter=1  | tool=set_light        | id=call_00_uSVF9HmMbg3mTH3tEAhb1841
    3047ms | TOOL_RES    | iter=1  | tool=set_light        | id=call_00_uSVF9HmMbg3mTH3tEAhb1841 | err=0
    3051ms | ITERATION   | iter=2  | err=0 | step
    3057ms | MODEL_REQ   | iter=2  | err=0 | request
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=5483 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=968, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=968
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=647
    4602ms | MODEL_RESP  | iter=2  | err=0 | ok
    4604ms |  RUN_DONE   | iter=0  | err=0 | done

assistant: 客厅灯已打开，亮度设置为 80%。
```

## 这个是 LGVL 日志
```
goldfish-armv8a-ap> smart_home  
=== Smart Home Agent Demo ===
backend: api.deepseek.com/v1/chat/completions model=deepseek-v4-flash
starting LVGL UI

[smart_home_lvgl] disp=0x417d3600 indev=0x41559e10 input=/dev/input0
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=5104 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=3810, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=3810
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=483
[cagent_ov] http_post done status=200 body_len=906
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=5356 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=3814, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=3814
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=1288
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=5732 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=3818, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=3818
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=803
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=5956 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=3822, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=3822
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=781
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=6668 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=3826, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=3826
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=975
[cagent_ov] http_post POST api.deepseek.com:443/v1/chat/completions body=7544 resp_cap=8192 timeout=30000
[cagent_ov] connecting api.deepseek.com:443 (timeout 30000 ms)
[cagent_ov] DNS resolving api.deepseek.com ...
[cagent_ov] DNS resolved, creating socket ...
[cagent_ov] socket fd=3830, connecting (non-blocking) ...
[cagent_ov] tcp connected api.deepseek.com:443 fd=3830
[cagent_ov] TLS handshake OK: TLSv1.2 / TLS-ECDHE-RSA-WITH-AES-256-GCM-SHA384
[cagent_ov] HTTP status 200 header_bytes=484
[cagent_ov] http_post done status=200 body_len=889
```