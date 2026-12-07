// Run with livescript run hello.sc from any shell.
int fib(int n)
{
   if (n < 2)
      return n;
   return fib(n - 1) + fib(n - 2);
}

int main()
{
   printfln("Hello from LiveScript on SolarOS");
   uint32_t t0 = micros();
   int f = fib(24);
   uint32_t t = micros() - t0;
   printfln("fib(24) = %d in %d us", f, t);
   float x = 1.5;
   for (int i = 0; i < 4; i++)
   {
      x = x * 2;
   }
   printfln("1.5 * 16 = %f", x);
   return 0;
}
