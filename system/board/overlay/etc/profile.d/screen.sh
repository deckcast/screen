# The shell of the technician.
export EDITOR=nano
PS1='\[\e[1m\]\h\[\e[0m\] \w \$ '
alias ll='ls -l'
if [ -t 1 ]; then
    echo 'DeckCast Screen. "screenctl" shows the commands. Your video files go in /data/videos.'
fi
