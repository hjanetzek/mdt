# devkit.sh - the development setup (devkit.conf), for the shell tools:
#   . "$(dirname "$0")/devkit.sh"
# sets PORT (if unset: the parent of the script's directory) and PI_HOST,
# PI_SERIAL, PI_MAC, NET_INTERFACE, NET_RANGE, LOG_HOST from devkit.conf;
# MDT_<NAME> in the environment overrides.
PORT="${PORT:-$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)}"
if [ -f "$PORT/devkit.conf" ]; then
	. "$PORT/devkit.conf"
fi
for _name in PI_HOST PI_SERIAL PI_MAC NET_INTERFACE NET_RANGE LOG_HOST; do
	eval "_value=\${MDT_$_name:-}"
	[ -n "$_value" ] && eval "$_name=\$_value"
done
unset _name _value

# devkit_need NAME...: stop with a hint if a value is missing
devkit_need ()
{
	for _name in "$@"; do
		eval "_value=\${$_name:-}"
		if [ -z "$_value" ]; then
			echo "$_name is not set: copy $PORT/devkit.conf.example to devkit.conf and adjust (or set MDT_$_name)" >&2
			exit 1
		fi
	done
}
