#!/bin/bash

##############
#
# USAGE:
# run-gh-all-repos.sh <cmd> [<args> ...]
#
# The <cmd> parameter must be one of the commands listed in 'gh --help'
#
# all other arguments (including any subcommand, if needed) are passed through
# without modification to the gh command, with the hostname and '--repo' options
# set according to the repo URL from .gitmodules.
#
# Note: if the GH_HOST environment variable is already set, this will be passed
# through and it will override any host found in the urls.  Otherwise GH_HOST will
# be set to the hostname found in the url for every submodule repo.
#
##############

die() {
  echo "ERROR: $*" >&2
  exit 1
}

do_run_gh() {
  URL=$1
  shift

  # Remove any procotol spec (ssh, https, git, etc)
  URL=${URL#*://}

  # Remove the username if specified as user@host
  # (authentication in gh is via token, not username)
  URL=${URL#*@}

  # The repo will be everything after the first separator
  # also trim off any .git extension, if present
  GH_REPO=${URL#*[:/]}
  GH_REPO=${GH_REPO%.git}

  # If GH_HOST is set, gh will honor this.  Just pass it through
  LOCAL_GH_HOST="${GH_HOST:-${URL%%[:/]*}}"

  echo "Executing gh $GH_CMD in repo $GH_REPO on $LOCAL_GH_HOST" >&2
  eval env GH_HOST=${LOCAL_GH_HOST} gh "${GH_CMD}" --repo "${GH_REPO}" "$@"
  return $?
}

GH_CMD="$1"
shift
[[ -n "${GH_CMD}" ]] || die "Specify a gh command to run as first parameter (see gh --help)"

ORIGIN_URL=${ORIGIN_URL:-$(git remote get-url origin)}
[[ -n "${ORIGIN_URL}" ]] || die "ORIGIN_URL must be set or there must be a remote called 'origin'"

[[ -n "${GH_TOKEN}" ]] || [[ -n "${GH_ENTERPRISE_TOKEN}" ]] || die "Either GH_TOKEN or GH_ENTERPRISE_TOKEN must be set"

# Check if this is using a --json parameter.  If so, we can make the output more friendly
if [[ "$*" == *--json* ]]
then
  # yes, we want json output
  # make the output an array
  OPENING_CHAR="["
  SEPARATOR_CHAR=","
  CLOSING_CHAR="]"
else
  # Do not add anything
  OPENING_CHAR=""
  SEPARATOR_CHAR=""
  CLOSING_CHAR=""
fi

# Now run the same "gh" command on the base and all submodules
[[ -z "$OPENING_CHAR" ]] || echo "${OPENING_CHAR}"
do_run_gh "$ORIGIN_URL" "$*"
sed -e 's/\s*//g' .gitmodules | awk -F = -e '$1 == "url" { print $2 }' | while read SUBMODULE_URL
do
  # if making JSON output, add a comma between each run
  # (each run of gh will be an entry in the resulting array)
  [[ -z "$SEPARATOR_CHAR" ]] || echo "${SEPARATOR_CHAR}"
  do_run_gh "$SUBMODULE_URL" "$@"

  # if gh fails, it usually produces no output at all.  Adding "null"
  # allows this to still be parsed as an empty entry for JSON output.
  [[ $? -eq 0 ]] || [[ -z "$SEPARATOR_CHAR" ]] || echo 'null'
done
[[ -z "$SEPARATOR_CHAR" ]] || echo "${CLOSING_CHAR}"
