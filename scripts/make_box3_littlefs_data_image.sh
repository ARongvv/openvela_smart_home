#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
OPENVELA_ROOT="$(cd "${PROJECT_ROOT}/.." && pwd)"
SMART_HOME_DIR="${PROJECT_ROOT}/demos/smart_home"
OUT_DIR="${OPENVELA_ROOT}/out/box3_littlefs_data"
STAGING_DIR="${OUT_DIR}/staging"

DATA_SIZE="${DATA_SIZE:-0x100000}"
BLOCK_SIZE="${BLOCK_SIZE:-4096}"
PAGE_SIZE="${PAGE_SIZE:-1024}"
OUT_IMAGE="${OUT_IMAGE:-${OUT_DIR}/data_lfs.bin}"
MKLITTLEFS="${MKLITTLEFS:-${OPENVELA_ROOT}/vendor/artinchip/tools/scripts/mklittlefs}"
WITH_ICONS="${WITH_ICONS:-1}"
WITH_FONTS="${WITH_FONTS:-1}"
WITH_CONFIG="${WITH_CONFIG:-1}"
WITH_SECRETS="${WITH_SECRETS:-0}"
CONFIG_DIR="${CONFIG_DIR:-${SMART_HOME_DIR}/res/config}"
SECRETS_FILE="${SECRETS_FILE:-${CONFIG_DIR}/secrets.json}"

if [[ ! -x "${MKLITTLEFS}" ]]; then
  echo "mklittlefs not found or not executable: ${MKLITTLEFS}" >&2
  echo "Set MKLITTLEFS=/path/to/mklittlefs and retry." >&2
  exit 1
fi

rm -rf "${STAGING_DIR}"
mkdir -p "${STAGING_DIR}/res/skills"

cp "${SMART_HOME_DIR}"/res/skills/*.md "${STAGING_DIR}/res/skills/"

if [[ "${WITH_ICONS}" == "1" ]]; then
  mkdir -p "${STAGING_DIR}/res/icons"
  cp "${SMART_HOME_DIR}"/res/icons/*.png "${STAGING_DIR}/res/icons/"
fi

if [[ "${WITH_FONTS}" == "1" ]]; then
  mkdir -p "${STAGING_DIR}/res/fonts"
  # Use subset fonts if available and fall back to originals.
  for font in MiSans-Normal.ttf; do
    subset="${SMART_HOME_DIR}/res/fonts/${font%.ttf}-subset.ttf"
    if [[ -f "${subset}" ]]; then
      cp "${subset}" "${STAGING_DIR}/res/fonts/${font}"
    elif [[ -f "${SMART_HOME_DIR}/res/fonts/${font}" ]]; then
      echo "WARNING: using full-size ${font} (run scripts/subset_font.sh first)" >&2
      cp "${SMART_HOME_DIR}/res/fonts/${font}" "${STAGING_DIR}/res/fonts/"
    fi
  done
fi

if [[ "${WITH_CONFIG}" == "1" ]]; then
  if [[ ! -d "${CONFIG_DIR}" ]]; then
    echo "config directory not found: ${CONFIG_DIR}" >&2
    exit 1
  fi

  mkdir -p "${STAGING_DIR}/smart_home"
  config_count=0
  while IFS= read -r -d '' config_file; do
    if [[ "${config_file}" == "${SECRETS_FILE}" ]]; then
      continue
    fi
    cp "${config_file}" "${STAGING_DIR}/smart_home/$(basename "${config_file}")"
    config_count=$((config_count + 1))
  done < <(find "${CONFIG_DIR}" -maxdepth 1 -type f -name '*.json' -print0)

  if [[ "${config_count}" -eq 0 ]]; then
    echo "no non-secret JSON config found in ${CONFIG_DIR}" >&2
    exit 1
  fi
fi

if [[ "${WITH_SECRETS}" == "1" ]]; then
  if [[ ! -f "${SECRETS_FILE}" ]]; then
    echo "secrets file not found: ${SECRETS_FILE}" >&2
    exit 1
  fi
  mkdir -p "${STAGING_DIR}/smart_home"
  cp "${SECRETS_FILE}" "${STAGING_DIR}/smart_home/secrets.json"
fi

mkdir -p "$(dirname "${OUT_IMAGE}")"

"${MKLITTLEFS}" \
  -c "${STAGING_DIR}" \
  -b "${BLOCK_SIZE}" \
  -p "${PAGE_SIZE}" \
  -s "${DATA_SIZE}" \
  "${OUT_IMAGE}"

echo "LittleFS image: ${OUT_IMAGE}"
echo "Staged files:"
find "${STAGING_DIR}" -type f -printf '  /%P\n' | sort
echo "Flash with:"
echo "  esptool --chip esp32s3 --port /dev/ttyACM0 --baud 921600 write-flash 0xE00000 ${OUT_IMAGE}"
