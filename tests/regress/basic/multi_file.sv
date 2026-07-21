/// 多文件编译演示 — DUT + TB 合并为单文件(ctest 兼容)
module multi_tb;
    reg a, b, cin;
    wire sum, cout;
    adder uut (.a(a), .b(b), .cin(cin), .sum(sum), .cout(cout));

    initial begin
        a=0; b=0; cin=0; #1 $display("%b%b%b → sum=%b cout=%b", a,b,cin,sum,cout);
        a=1; b=0; cin=0; #1 $display("%b%b%b → sum=%b cout=%b", a,b,cin,sum,cout);
        a=1; b=1; cin=1; #1 $display("%b%b%b → sum=%b cout=%b", a,b,cin,sum,cout);
        $finish;
    end
endmodule

module adder(input a, b, cin, output sum, cout);
    assign sum = a ^ b ^ cin;
    assign cout = (a & b) | (a & cin) | (b & cin);
endmodule
