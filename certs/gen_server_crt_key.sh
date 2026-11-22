#!/bin/bash

SERVER_IP=192.168.1.17

openssl genrsa -out server.key 2048
openssl req -new -key server.key -out server.csr \
  -subj "/C=PL/O=OTA-Thesis/CN=$SERVER_IP"
openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
  -out server.crt -days 365 -sha256 \
  -extfile <(printf "subjectAltName=IP:$SERVER_IP,DNS:localhost\nbasicConstraints=CA:FALSE\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n")

openssl verify -CAfile ca.crt server.crt
openssl x509 -in server.crt -noout -ext subjectAltName
