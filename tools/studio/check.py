"""Check local TLS response on both listeners. No keys, uploads or cloud calls."""
import socket
import ssl

ctx = ssl.create_default_context(cafile='/run/xiaote/server.crt')
for port in (8844,8845):
    with socket.create_connection(('127.0.0.1',port),timeout=3) as conn:
        with ctx.wrap_socket(conn,server_hostname='xiaote.home') as tls:
            tls.sendall(b'GET / HTTP/1.0\r\nHost: localhost\r\n\r\n')
            if b' 403 ' not in tls.makefile('rb').readline(128):
                raise SystemExit(1)
