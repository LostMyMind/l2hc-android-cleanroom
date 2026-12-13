#!/bin/bash
CD=~/l2hc_re/unidbg; CP=$(cat /tmp/l2hc_cp.txt)
F1=$1 F2=$2 A1=$3 A2=$4 java -cp "/tmp/l2hc_classes:$CP:$CD/unidbg-android/target/classes" \
  com.github.unidbg.l2hc.L2hcPipeline /home/erhii/l2hc_re/libl2hcV2_huawei.so 96000 960 2>&1 | grep '^POSTQ#'
