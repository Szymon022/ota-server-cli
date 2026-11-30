#!/bin/bash

openssl genrsa -out client.key 2048
openssl req -new -key client.key -out client.csr \
  -subj "/C=PL/O=OTA-Thesis/CN=esp32-client"
openssl x509 -req -in client.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
  -out client.crt -days 365 -sha256 \
  -extfile <(printf "basicConstraints=CA:FALSE\nkeyUsage=digitalSignature\nextendedKeyUsage=clientAuth\n")

openssl verify -CAfile ca.crt client.crt
openssl x509 -in client.crt -noout -ext extendedKeyUsage
