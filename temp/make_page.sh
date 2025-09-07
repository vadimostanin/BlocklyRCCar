#!/bin/bash

HTML_FILE="index.html"

# Сжимаем в GZIP
gzip -9 -k "$HTML_FILE"

echo "Ready! file: $HEADER_FILE"
