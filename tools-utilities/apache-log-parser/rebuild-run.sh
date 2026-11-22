
#rm *.o
rm *.bin

{
g++ -pedantic -Wall -Werror=format -Werror=overflow -Werror=return-type -Wdouble-promotion -Werror=reorder -Werror=switch -o apache-log-parser.bin main.cpp
} &&
{
echo -e "\033[32m=====| \033[92mrun\033[32m |=====\033[39m"
./apache-log-parser.bin test-log.txt > out.csv
}
