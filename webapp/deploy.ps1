$ErrorActionPreference = "Stop"

$NAS_USER   = "ChairTic"
$NAS_HOST   = "192.168.1.62"
$REMOTE_DIR = "/mnt/mainpool/apps/volti/dist"

npm.cmd run build

ssh "$NAS_USER@$NAS_HOST" "rm -rf ${REMOTE_DIR}_tmp && mkdir -p ${REMOTE_DIR}_tmp"
scp -r ./dist/* "${NAS_USER}@${NAS_HOST}:${REMOTE_DIR}_tmp/"
ssh "$NAS_USER@$NAS_HOST" "rm -rf ${REMOTE_DIR}/* && mv ${REMOTE_DIR}_tmp/* ${REMOTE_DIR}/ && rmdir ${REMOTE_DIR}_tmp"